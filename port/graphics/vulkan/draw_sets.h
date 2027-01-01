/* port/graphics/vulkan/draw_sets.h: prepares the constants and descriptor set for a draw.
   Start at port_vk_pixel_set to see how the set names the uniform slot, the corner buffer,
   the textures and the images the draw uses as inputs. port_vk_pixel_uniforms fills the
   constants for the slot.
   This file also pairs a color image with a depth buffer in a framebuffer and snaps
   corner coordinates to the software rasterizer's grid.
   Part of graphics_vulkan.c. */

/* a color image's framebuffer with the depth buffer's image beside it, made
   again where the last one had another depth buffer; 1 when it is there */
static int port_vk_both_framebuffer(struct port_vulkan_image *image, struct port_vulkan_image *depth)
{
	VkFramebufferCreateInfo info;
	VkImageView views[2];
	if (image->both_framebuffer && image->both_depth_view == depth->view)
		return 1;
	if (image->both_framebuffer)
	{
		if (!port_vk_flush(PORT_DRAIN_IMAGE))
			return 0;
		vkDestroyFramebuffer(port_vk_device, image->both_framebuffer, NULL);
		image->both_framebuffer = VK_NULL_HANDLE;
	}
	views[0] = image->view;
	views[1] = depth->view;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	info.renderPass = image->stencil_bytes ? port_vk_stencil_pass : port_vk_passes[PORT_VK_KEPT][PORT_VK_KEPT];
	info.attachmentCount = 2;
	info.pAttachments = views;
	info.width = image->width;
	info.height = image->height;
	info.layers = 1;
	if (vkCreateFramebuffer(port_vk_device, &info, NULL, &image->both_framebuffer) != VK_SUCCESS)
	{
		image->both_framebuffer = VK_NULL_HANDLE;
		return 0;
	}
	image->both_depth_view = depth->view;
	return 1;
}

/* Only snap the card's window coordinates strictly inside this range, in both scalar and vector code. */
#define PORT_VK_SNAP_LIMIT 32768.0f

/* Snaps a window coordinate to the software rasterizer's grid of PORT_RASTER_STEP steps per pixel,
   with a pixel center at step zero (port_raster_snap_corners). Multiplying by w and dividing again on the card
   can change the last bit. Starting on the grid keeps that rounding from moving an edge to the next step. */
static float port_vk_on_step(float value)
{
	if (!(fabsf(value) < PORT_VK_SNAP_LIMIT))
		return value;
	return (float)lrintf((value - 0.5f) * (float)PORT_RASTER_STEP) / (float)PORT_RASTER_STEP + 0.5f;
}

/* Converts a corner's grid step back to a window coordinate without rounding the corner twice.
   port_raster_snap_corners rounds the same product with lrintf or uses SSE only when both
   x87 and SSE round to nearest. A coordinate too far out comes back unchanged even if it has
   a step. Every coordinate for which the rasterizer supplies no step also fails this range test. */
static inline float port_vk_from_step(float value, long step)
{
	if (!(fabsf(value) < PORT_VK_SNAP_LIMIT))
		return value;
	return (float)step / (float)PORT_RASTER_STEP + 0.5f;
}

/* Does the shader read four color bytes per texel? This includes target images,
   their snapshots and depth words read as color. Raw depth textures hold floats. */
static int port_vk_texture_of_bytes(struct port_vulkan_texture const *texture)
{
	return texture && (texture->target || texture->snapshot || texture->texel_bytes == 4 ||
		(texture->depth_copy && !texture->raw_depths));
}


/* Fills the base block of the draw's uniform slot. Each PORT_U_ offset in graphics_shader.h
   counts vectors of four floats. It uses the texture images' channel divisors when available and 255 otherwise. */
static void port_vk_pixel_uniforms(struct port_pixel_state const *pixel, struct port_vulkan_texture *const textures[],
	float *uniforms)
{
	static float const bytes[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
	DWORD matrices[PORT_TEXTURE_STAGES][4];
	int have_matrices = 0, k;
	/* Only unused bump matrices need clearing. Every other field in
	   the base block is assigned below. */
	memset(uniforms + 4 * PORT_U_PUSH, 0, PORT_TEXTURE_STAGES * 4 * sizeof(float));
	for (k = 0; k < 8; k++)
	{
		port_vk_word_color(pixel->definition.PSConstant0[k], uniforms + 4 * (PORT_U_C0 + k));
		port_vk_word_color(pixel->definition.PSConstant1[k], uniforms + 4 * (PORT_U_C1 + k));
	}
	port_vk_word_color(pixel->final_constants[0], uniforms + 4 * PORT_U_FINAL);
	port_vk_word_color(pixel->final_constants[1], uniforms + 4 * (PORT_U_FINAL + 1));
	port_vk_word_color(D3D__RenderState[D3DRS_FOGCOLOR] | 0xff000000u, uniforms + 4 * PORT_U_FOG);
	port_vk_word_color(pixel->blend_color, uniforms + 4 * PORT_U_BLEND);

	uniforms[4 * PORT_U_TESTS] = (float)pixel->alpha_reference;
	uniforms[4 * PORT_U_TESTS + 1] = pixel->depth_near_test;
	uniforms[4 * PORT_U_TESTS + 2] = pixel->depth_far;
	/* The exact shader adds the depth offset on w to the pixel's w.
	   The lighter path adds it at the corners. On z it is in the triangle's plane already. */
	uniforms[4 * PORT_U_TESTS + 3] = pixel->depth == D3DZB_USEW && pixel->depth_offset ? pixel->depth_offset_units : 0.0f;

	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
	{
		struct port_sampler const *sampler = &pixel->samplers[k];
		float *texel = uniforms + 4 * (PORT_U_TEXEL + 3 * k);
		port_stage_lod_numbers(sampler, uniforms + 4 * (PORT_U_LOD + 2 * k));

		texel[0] = (float)sampler->width;
		texel[1] = (float)sampler->height;
		texel[2] = (float)sampler->address_u;
		texel[3] = (float)sampler->address_v;
		texel[4] = sampler->mag_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
		texel[5] = sampler->min_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
		texel[6] = sampler->linear ? 1.0f : 0.0f;
		texel[7] = textures && port_vk_texture_of_bytes(textures[k]) ? 1.0f : 0.0f;
		port_vk_word_color(sampler->border, texel + 8);

		/* A render target uses 255 as the divisor for every channel. */
		port_shader_store_reciprocals(k, textures && textures[k] && (textures[k]->texel_bytes == 4 ||
			textures[k]->texel_bytes == PORT_VK_FOURS) ? textures[k]->divisors : bytes, uniforms);
		uniforms[4 * PORT_U_DEPTH + k] = sampler->volume ? (float)(sampler->depth ? sampler->depth : 1) : 1.0f;
		uniforms[4 * PORT_U_ADDRESS_W + k] = (float)sampler->address_w;
		if (pixel->texture_modes[k] == PORT_MODE_BUMP)
		{
			if (!have_matrices)
			{
				port_pixel_push_words(matrices);
				have_matrices = 1;
			}
			memcpy(uniforms + 4 * (PORT_U_PUSH + k), matrices[k], sizeof(matrices[k]));
		}
	}
}

/* What a stage without a texture has in its set: an image of one texel that
   no shader reads. The specification lets such a place stay empty, but the
   software driver of Mesa 22 (Debian 12's) looks at every place of a set and
   ends the program at an empty one. And a kept set would go on naming the
   view of an earlier draw, which may be gone. Called with the commands begun;
   0 when it cannot be made */
static struct port_vulkan_texture port_vk_nothing;
static int port_vk_nothing_ready(void)
{
	struct port_sampler one;
	if (port_vk_nothing.used)
		return 1;
	memset(&one, 0, sizeof(one));
	one.width = one.height = one.depth = one.mip_levels = 1;
	if (!port_vk_sampler() || !port_vk_texture_create(&port_vk_nothing, &one, 16, NULL))
	{
		port_vk_texture_destroy(&port_vk_nothing);
		return 0;
	}
	/* (where memory is short, freeing textures for it may give the
	   commands recorded so far to the card) */
	if (!port_vk_begin())
		return 0;
	port_vk_texture_layout(port_vk_commands, &port_vk_nothing, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	return 1;
}

/* the constants of the draw being recorded and of the one before it, as their
   slots have them: made here and copied into the slot (the slots' memory may be
   slow to read back), so that a draw can be compared with the last one */
static float port_vk_uniforms[2][PORT_VULKAN_UNIFORM_SLOT / sizeof(float)] __attribute__((aligned(64)));
static int port_vk_uniforms_now;

/* Only stippled shapes declare the extra rows. The rest of a slot is
   alignment padding. Joined draws always have the same shader. */
static size_t port_vk_uniform_size(int stipple)
{
	return 16 * (PORT_U_VECTORS + (stipple ? PORT_U_STIPPLE_VECTORS : 0));
}

/* Fills one request to update a descriptor binding. The caller submits the
   request with vkUpdateDescriptorSets. */
static void port_vk_set_writes(VkWriteDescriptorSet *write, VkDescriptorSet set, uint32_t binding, VkFlags type,
	VkDescriptorImageInfo const *image, VkDescriptorBufferInfo const *buffer)
{
	memset(write, 0, sizeof(*write));
	write->sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	write->dstSet = set;
	write->dstBinding = binding;
	write->descriptorCount = 1;
	write->descriptorType = type;
	write->pImageInfo = image;
	write->pBufferInfo = buffer;
}

/* Takes the next uniform slot for a draw, fills it and gives its descriptor set in *set.
   The caller has made sure that a slot is free. The constants are those of
   port_vk_uniforms[port_vk_uniforms_now]. The set is the one kept for the slot
   (draw_rings.h): its buffers are written once, as it is made, the draw's images and
   samplers each time. target is the view of the target's color image, depth that of the
   depth buffer's depth part (VK_NULL_HANDLE for none).
   The bindings are those of port_vk_pixel_start (shaders.h): the textures, then the uniform
   slot, the corners' buffer, the target's color and the depth.
   Returns 1, or 0 where the driver gave no set. The slot is then not taken. */
static int port_vk_pixel_set(struct port_vulkan_texture *const textures[], VkSampler const samplers[], VkImageView target,
	VkImageView depth, size_t bytes, VkDescriptorSet *set)
{
	uint32_t const slot = PORT_VK_PART * PORT_VULKAN_UNIFORM_SLOTS + port_vk_uniform_used;
	VkDescriptorSet *kept = &port_vk_slot_sets[PORT_VK_PART][port_vk_uniform_used];
	VkWriteDescriptorSet writes[PORT_TEXTURE_STAGES + 4];
	VkDescriptorImageInfo attachments[2], images[PORT_TEXTURE_STAGES];
	VkDescriptorBufferInfo buffers[2];
	uint32_t n = 0;
	int stage;
	if (!*kept)
	{
		VkDescriptorSetAllocateInfo info;
		memset(&info, 0, sizeof(info));
		info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
		info.descriptorPool = port_vk_descriptor_pools[PORT_VK_PART];
		info.descriptorSetCount = 1;
		info.pSetLayouts = &port_vk_pixel_set_layout;
		if (vkAllocateDescriptorSets(port_vk_device, &info, set) != VK_SUCCESS)
			return 0;
		*kept = *set;
		buffers[0].buffer = port_vk_uniform_buffer;
		buffers[0].offset = (VkDeviceSize)slot * PORT_VULKAN_UNIFORM_SLOT;
		buffers[0].range = PORT_VULKAN_UNIFORM_SLOT;
		port_vk_set_writes(&writes[n++], *set, PORT_TEXTURE_STAGES, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, NULL, &buffers[0]);
		/* Bind only this part's corner data. Both the vertex shader and
		   the pixel shaders that read all three corners count from the
		   part's start. The corner numbers that follow lie outside this
		   range. They are indices in shared mode and vertex inputs in chip. */
		buffers[1].buffer = port_vk_vertex_buffer;
		buffers[1].offset = port_vk_corners_at(PORT_VK_PART);
		buffers[1].range = port_vk_corner_range;
		port_vk_set_writes(&writes[n++], *set, PORT_TEXTURE_STAGES + 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NULL,
			&buffers[1]);
	}
	*set = *kept;
	memcpy(port_vk_uniform_bytes + (size_t)slot * PORT_VULKAN_UNIFORM_SLOT, port_vk_uniforms[port_vk_uniforms_now], bytes);
	/* Shader blending reads color and the early depth test reads depth.
	   Both use the pass's general layout. A depth-only pass supplies neither input. */
	memset(attachments, 0, sizeof(attachments));
	attachments[0].imageLayout = attachments[1].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
	attachments[0].imageView = target;
	attachments[1].imageView = depth;
	if (port_vk_blend_reads && target)
		port_vk_set_writes(&writes[n++], *set, PORT_TEXTURE_STAGES + 2, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,
			&attachments[0], NULL);
	if (port_vk_depth_reads && depth)
		port_vk_set_writes(&writes[n++], *set, PORT_TEXTURE_STAGES + 3, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,
			&attachments[1], NULL);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		images[stage].sampler = samplers[stage];
		images[stage].imageView = (textures[stage] ? textures[stage] : &port_vk_nothing)->view;
		images[stage].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		port_vk_set_writes(&writes[n++], *set, (uint32_t)stage, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &images[stage],
			NULL);
	}
	vkUpdateDescriptorSets(port_vk_device, n, writes, 0, NULL);
	port_vk_uniform_used++;
	return 1;
}

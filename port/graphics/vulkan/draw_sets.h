/* port/graphics/vulkan/draw_sets.h: what a draw hands its shaders: the uniform slot and the descriptor set */

/* a colour image's framebuffer with the depth buffer's image beside it */
static VkFramebuffer port_vk_both_framebuffer(struct port_vulkan_image *image, struct port_vulkan_image *depth)
{
	VkFramebufferCreateInfo info;
	VkImageView views[2];
	if (image->both_framebuffer && image->both_depth_view == depth->view)
		return image->both_framebuffer;
	if (image->both_framebuffer)
	{
		port_vk_flush(PORT_DRAIN_IMAGE);
		vkDestroyFramebuffer(port_vk_device, image->both_framebuffer, NULL);
		image->both_framebuffer = VK_NULL_HANDLE;
	}
	views[0] = image->view;
	views[1] = depth->view;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	info.renderPass = port_vk_both_pass;
	info.attachmentCount = 2;
	info.pAttachments = views;
	info.width = image->width;
	info.height = image->height;
	info.layers = 1;
	if (vkCreateFramebuffer(port_vk_device, &info, NULL, &image->both_framebuffer) != VK_SUCCESS)
	{
		image->both_framebuffer = VK_NULL_HANDLE;
		return VK_NULL_HANDLE;
	}
	image->both_depth_view = depth->view;
	return image->both_framebuffer;
}

/* a corner's place in the window on the software rasteriser's step
   (PORT_RASTER_STEP of a pixel, the pixel's centre at the whole step:
   graphics_raster.c's port_raster_snap). A corner with its own w goes to the host device times w and
   comes back from the host's division a last bit off; given on the step,
   it lands on the same step there, so both rasterisers cut the triangle
   from the same three places and cover the same pixels. */
static float port_vk_on_step(float value)
{
	if (!(fabsf(value) < 32768.0f))
		return value;
	return (float)lrintf((value - 0.5f) * (float)PORT_RASTER_STEP) / (float)PORT_RASTER_STEP + 0.5f;
}

/* the same place from its step where the caller has it
   already (port_raster_snap_corners: lrintf of the same product, or the
   SSE unit's conversion only where both units round to the nearest, which
   is the same whole number), so a triangle weighed through 1/w takes no
   second rounding of each corner; a place too far out comes back as it is,
   as above (one port_raster_snap passes over has no step, and is too far
   out here too) */
static inline float port_vk_from_step(float value, long step)
{
	if (!(fabsf(value) < 32768.0f))
		return value;
	return (float)step / (float)PORT_RASTER_STEP + 0.5f;
}

/* a colour word to four parts, as graphics_pixel.c's port_word_color */
static void port_vk_word_color(DWORD word, float out[4])
{
	out[0] = (float)((word >> 16) & 0xff) / 255.0f;
	out[1] = (float)((word >> 8) & 0xff) / 255.0f;
	out[2] = (float)(word & 0xff) / 255.0f;
	out[3] = (float)(word >> 24) / 255.0f;
}

/* whether a stage's image is one of bytes: a render target's own (or its
   copy for a draw into it), or a texture's made so */
static int port_vk_texture_of_bytes(struct port_vulkan_texture const *texture)
{
	return texture && (texture->target || texture->snapshot || texture->texel_bytes == 4 ||
		(texture->depth_colour && !texture->raw_depths));
}

/* the draw's uniform vectors (graphics_shader.c's PORT_U_ numbers): each stage's two constants, the
   final combiner's two, the fog colour, the alpha reference and the depth clip planes, and each
   stage's numbers for its level of detail and its texel reads (textures: the images the draw reads,
   whose divisors go with them where they hold bytes) */
static void port_vk_pixel_uniforms(struct port_pixel_state const *pixel, struct port_vulkan_texture *const textures[],
	float *u)
{
	int k;
	memset(u, 0, PORT_VULKAN_UNIFORM_SLOT);
	for (k = 0; k < 8; k++)
	{
		port_vk_word_color(pixel->definition.PSConstant0[k], u + 4 * k);
		port_vk_word_color(pixel->definition.PSConstant1[k], u + 4 * (8 + k));
	}
	port_vk_word_color(pixel->final_constants[0], u + 4 * 16);
	port_vk_word_color(pixel->final_constants[1], u + 4 * 17);
	port_vk_word_color(D3D__RenderState[D3DRS_FOGCOLOR] | 0xff000000u, u + 4 * 18);
	u[4 * 21] = (float)pixel->alpha_reference;
	u[4 * 21 + 1] = pixel->depth_near_test;
	u[4 * 21 + 2] = pixel->depth_far;
	/* the depth offset on w, which the shader adds to the pixel's w (on z
	   it is in the triangle's plane already) */
	u[4 * 21 + 3] = pixel->depth == 2 && pixel->depth_offset ? pixel->depth_offset_units : 0.0f;
	/* each stage's eight numbers for its level of detail at a pixel
	   (port_stage_lod_numbers), two vectors a stage from 22 */
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
		port_stage_lod_numbers(&pixel->samplers[k], u + 4 * (22 + 2 * k));
	/* each stage's three vectors for its texel reads, from 30
	   (graphics_pixel.c's port_sample_lod and port_sample take the same
	   numbers from the sampler): level 0's width and height and the
	   address modes; the magnifying and minifying filters (1 linear), 1
	   for coordinates in texels, 1 for an image of bytes; the border
	   colour as port_word_color makes it */
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
	{
		struct port_sampler const *s = &pixel->samplers[k];
		float *v = u + 4 * (30 + 3 * k);
		v[0] = (float)s->width;
		v[1] = (float)s->height;
		v[2] = (float)s->address_u;
		v[3] = (float)s->address_v;
		v[4] = s->mag_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
		v[5] = s->min_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
		v[6] = s->linear ? 1.0f : 0.0f;
		v[7] = textures && port_vk_texture_of_bytes(textures[k]) ? 1.0f : 0.0f;
		port_vk_word_color(s->border, v + 8);
		/* the divisors of an image of bytes' channels, 50 to
		   53, a vector a stage: a texture's of bytes its own
		   (port_vk_texture_divisors), a render target's own image's 255 */
		if (textures && textures[k] && (textures[k]->texel_bytes == 4 || textures[k]->texel_bytes == PORT_VK_FOURS))
			memcpy(u + 4 * (50 + k), textures[k]->divisors, 4 * sizeof(float));
		else
			u[4 * (50 + k)] = u[4 * (50 + k) + 1] = u[4 * (50 + k) + 2] = u[4 * (50 + k) + 3] = 255.0f;
		/* a volume's level 0 depth and its third address mode: 48 and
		   49, a part a stage */
		u[4 * 48 + k] = s->volume ? (float)(s->depth ? s->depth : 1) : 1.0f;
		u[4 * 49 + k] = (float)s->address_w;
		/* the four numbers of a stage of the water's (texture
		   mode 6), 42 to 45, a vector a stage */
		if (pixel->texture_modes[k] == 6)
		{
			DWORD words[PORT_TEXTURE_STAGES][4];
			port_pixel_push_words(words);
			memcpy(u + 4 * (42 + k), words[k], sizeof(words[k]));
		}
	}
	/* the blend colour (19), for the shaders that blend themselves */
	port_vk_word_color(pixel->blend_color, u + 4 * 19);
}

/* what a stage without a texture has in its set: an image of one texel that
   no shader reads. The specification lets such a place stay empty, but the
   software driver of Mesa 22 (Debian 12's) looks at every place of a set and
   ends the program at an empty one; and a kept set would go on naming the
   view an earlier draw had there, which may be gone. 0 when it cannot be
   made */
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
	port_vk_texture_layout(&port_vk_nothing, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	return 1;
}

/* the constants of the draw being recorded and of the one
   before it, as their slots have them: made here and copied into the slot
   (the slots' memory may be slow to read back), so that a draw can be
   compared with the last one */
static float port_vk_uniforms[2][PORT_VULKAN_UNIFORM_SLOT / sizeof(float)] __attribute__((aligned(64)));
static int port_vk_uniforms_now;

/* one binding of a set, to be written */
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

/* The draw's descriptor set, at its uniform slot, which is filled: the slot's
   kept set (draw_rings.h), whose buffers are written the first time, and the
   draw's images. target: the view of the target's colour image, depth: of the
   depth buffer's depth part (VK_NULL_HANDLE for none) */
static int port_vk_pixel_set(struct port_vulkan_texture *const textures[], VkImageView target, VkImageView depth,
	VkDescriptorSet *set)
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
		/* the corners' buffer, the whole of this command buffer's part: the
		   shaders that weigh a pixel's parts themselves read its triangle's
		   corners from it, counted from the part's start */
		buffers[1].buffer = port_vk_vertex_buffer;
		buffers[1].offset = (VkDeviceSize)PORT_VK_PART * PORT_VULKAN_VERTEX_BYTES;
		buffers[1].range = PORT_VULKAN_VERTEX_BYTES;
		port_vk_set_writes(&writes[n++], *set, PORT_TEXTURE_STAGES + 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NULL,
			&buffers[1]);
	}
	*set = *kept;
	memcpy(port_vk_uniform_bytes + (size_t)slot * PORT_VULKAN_UNIFORM_SLOT, port_vk_uniforms[port_vk_uniforms_now],
		PORT_VULKAN_UNIFORM_SLOT);
	/* the target's colour image and the depth buffer's depth part as input
	   attachments, in the layout the pass has them in, for the shaders that
	   blend themselves and those with the early depth test (none in the depth
	   buffer's pass alone: no shape there reads the colour) */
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
		images[stage].sampler = port_vk_the_sampler;
		images[stage].imageView = (textures[stage] ? textures[stage] : &port_vk_nothing)->view;
		images[stage].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		port_vk_set_writes(&writes[n++], *set, (uint32_t)stage, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &images[stage],
			NULL);
	}
	vkUpdateDescriptorSets(port_vk_device, n, writes, 0, NULL);
	port_vk_uniform_used++;
	return 1;
}

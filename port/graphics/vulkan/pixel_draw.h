/* port/graphics/vulkan/pixel_draw.h: Records a draw through the pixel stage for Vulkan.
   Start at port_vk_draw_done. It selects the shader, textures, target images and pipeline.
   port_vk_draw_record splits the draw into commands as space permits.
   When the check also draws in memory, port_vulkan_software_drew updates the saved copies
   of the color and depth buffers.
   Part of graphics_vulkan.c. */

/* a draw on its way to the card: what the device asks for, and what the
   functions below find for it, in their order */
struct port_vk_draw
{
	struct port_target const *target;
	struct port_triangle const *triangles;       /* its triangles written out, or (NULL) */
	struct port_vertex_out const *vertices;      /* its vertices, USED of them, and each triangle's three among them */
	unsigned const (*places)[3];
	unsigned used, count;
	DWORD x0, y0, x1, y1;                        /* the rectangle it may draw in */
	VkFlags write;                               /* the color parts it writes */
	/* A draw that writes no color but tests the depth or the stencil (the
	   light passes' casters, whose color target lies over their depth
	   buffer) is drawn in the depth buffer's pass alone: its color target is
	   not touched. What it leaves is its depths and stencils, and the pixels
	   a visibility test counts. The alpha test, alpha kill and stipple pattern
	   can all discard pixels. Without the alpha test or alpha kill the shape
	   needs no program or texture read. Neither case blends (port_vk_reduce) */
	int depth_only;
	/* The color target is the depth buffer's own memory and the draw writes blue alone, the stencil byte: the
	   image is then that of the stencil bytes (stencil_bytes.h) */
	int stencils;
	struct port_pixel_state const *pixel;
	struct port_vk_light_writer writer;
	unsigned long serial;                        /* the visibility test it counts for (0: none) */
	struct port_shader_key shape;
	DWORD stipple[32];
	struct port_vulkan_texture *textures[PORT_TEXTURE_STAGES];
	VkSampler samplers[PORT_TEXTURE_STAGES];     /* The plain sampler unless the lighter path uses the stage's own sampler. */
	struct port_vulkan_image *image, *depth;     /* the color target's and the depth buffer's, NULL for none */
	struct port_vulkan_image *drawn;             /* the one the pass is the size of */
	VkPipeline pipeline;
	float blend_color[4];
	uint32_t stencil[3];                         /* its masks (read, written) and reference */
};

/* Describes the draw's depth buffer for both the card and the software comparison. */
PORT_VK_INLINE void port_vk_depth_target(struct port_pixel_state const *pixel, struct port_target *target)
{
	memset(target, 0, sizeof(*target));
	target->physical = pixel->depth_physical;
	target->bits = pixel->depth_bits;
	target->width = pixel->depth_width;
	target->height = pixel->depth_height;
	target->pitch = pixel->depth_pitch;
	target->format = PORT_DEPTH_FORMAT;
	target->depth = 1;
}

/* Draw preparation returns PORT_VKP_DRAWN (0) on success or a PORT_VKP_ reason for drawing in software. */

/* the draw's shape, and the textures its shader reads */
static int port_vk_draw_shape(struct port_vk_draw *draw, struct port_pixel_state *reduced)
{
	struct port_shader_key *shape = &draw->shape;
	struct port_pixel_state const *pixel;
	int stage;
	if (draw->depth_only)
	{
		*reduced = *draw->pixel;
		port_vk_reduce(reduced);
		draw->pixel = reduced;
	}
	pixel = draw->pixel;
	port_vk_key_of(pixel, !draw->depth_only, shape);
	shape->stipple = (DWORD)port_stipple_rows(draw->stipple);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		DWORD const mode = shape->modes[stage];
		struct port_vulkan_texture *texture;
		int by_hand, bytes;
		if (!(draw->samplers[stage] = port_vk_sampler()))
			return PORT_VKP_OTHER;
		if (!(shape->reads & (1u << stage)) || !port_pixel_mode_reads(mode))
			continue;
		/* a depth texture: the shaders compare it under modes 1 and 2
		   alone; the software path reads it under the rest */
		if (pixel->samplers[stage].format == PORT_SHADOW_FORMAT && !shape->shadow_functions[stage])
			return PORT_VKP_TEXTURE;
		texture = draw->textures[stage] = port_vk_texture_of(&pixel->samplers[stage], port_vk_draw_now, draw->target->physical);
		if (!texture)
			return PORT_VKP_TEXTURE;
		bytes = port_vk_texture_of_bytes(texture);
		by_hand = port_vk_light && port_vk_light_by_hand(&pixel->samplers[stage], bytes && !texture->biased,
			texture->texel_bytes == PORT_VK_FLOAT_TEXEL, draw->stencils);
		if (by_hand && (texture->cube || texture->volume))
			return PORT_VKP_TEXTURE;
		shape->fixed[stage] = port_vk_fixed_of(&pixel->samplers[stage], mode, shape->shadow_functions[stage] != 0, bytes,
			texture->texel_bytes == PORT_VK_FOURS ? texture->divisors : NULL, by_hand);
		/* (a texture's own bytes hold the sign already) */
		if (bytes && !texture->biased)
			shape->signs |= (DWORD)(pixel->samplers[stage].signs & 15) << 4 * stage;
		if (port_vk_light && !by_hand)
			draw->samplers[stage] = port_vk_light_sampler(&pixel->samplers[stage], (DWORD)stage, mode);
	}
	return 0;
}

/* Finds the depth buffer's image for the draw. In the lighter way it also chooses how
   the image holds its depths. The buffer has to be at least as large as the target, as
   the software path tests the pixels within it alone. It may not share the target's
   memory, except in the depth buffer's pass alone and for a draw into its stencil bytes */
static int port_vk_draw_depth(struct port_vk_draw *draw)
{
	struct port_target const *target = draw->target;
	struct port_pixel_state const *pixel = draw->pixel;
	struct port_target buffer;
	DWORD const depth_end = pixel->depth_physical + pixel->depth_pitch * pixel->depth_height;
	DWORD const target_end = target->physical + target->pitch * target->height;
	if (!port_vk_depth_format || (!draw->depth_only && !port_vk_passes[PORT_VK_KEPT][PORT_VK_KEPT]) || !pixel->depth_bits ||
		target->width > pixel->depth_width || target->height > pixel->depth_height ||
		(!draw->depth_only && !draw->stencils && target->physical < depth_end && pixel->depth_physical < target_end))
		return PORT_VKP_DEPTH;
	port_vk_depth_target(pixel, &buffer);
	draw->depth = port_vk_image_of(&buffer, 1);
	/* (the color image may have made room for it) */
	if (!draw->depth || (draw->image && (!draw->image->used || draw->image->physical != target->physical)))
		return PORT_VKP_DEPTH;
	/* In the lighter way the image holds z or one over w. The shader writes a depth only
	   where the draw tests the other kind (struct port_shader_key's depth) */
	if (port_vk_light && pixel->depth)
	{
		port_vk_depth_kind(draw->depth, pixel->depth == PORT_VK_DEPTH_W);
		int const stored = draw->depth->over_w ? PORT_VK_DEPTH_W : PORT_VK_DEPTH_Z;
		draw->shape.depth = stored == pixel->depth ? 0 : stored;
	}
	return 0;
}

/* Does the draw go into the stencil bytes of the depth buffer under its target? The depth buffer that it tests, if any,
   has to be the same one with the same rows. Of a larger one the target would have other pixels. */
static int port_vk_draw_covers(struct port_vk_draw const *draw)
{
	struct port_target const *target = draw->target;
	struct port_pixel_state const *pixel = draw->pixel;
	return port_vk_writes_stencils(pixel, draw->write) && port_vk_depth_under(target) &&
		(!pixel->depth || (pixel->depth_physical == target->physical && pixel->depth_width == target->width &&
			pixel->depth_height == target->height && pixel->depth_pitch == target->pitch));
}

/* Prepares a draw that writes the depth buffer's stencil bytes as color.
   The draw uses the depth image even when the depth test is off.
   Its separate stencil image becomes the color target. */
static int port_vk_draw_stencils(struct port_vk_draw *draw)
{
	int const reason = draw->pixel->depth ? port_vk_draw_depth(draw) : 0;
	if (reason)
		return reason;
	if (!draw->pixel->depth)
		draw->depth = port_vk_depth_under(draw->target);
	if (!draw->depth || !port_vk_bring_memory(draw->depth) || !port_vk_stencils_part(draw->depth))
		return PORT_VKP_DEPTH;
	draw->image = draw->depth->stencils;
	draw->shape.stencils = 1;
	return 0;
}

/* the pipeline of the draw's shape and states */
static int port_vk_draw_pipeline(struct port_vk_draw *draw)
{
	struct port_vulkan_pipeline_key key;
	int const pass = port_vk_pass_kind(draw->stencils, draw->depth_only, draw->depth != NULL);
	int shader;
	port_vk_states_of(draw->pixel, pass, draw->write, draw->depth && draw->depth->over_w, &key);
	/* With merging on, try the last pipeline before hashing either key.
	   Both keys must match. The slot may have changed hands, and an
	   entry using an open pipeline owns its shader too. */
	if (port_vk_merging && port_vk_pipeline_last < port_vk_pipeline_count)
	{
		struct port_vulkan_pipeline const *last = &port_vk_pipeline_table[port_vk_pipeline_last];
		key.shader = last->key.shader;
		if (last->made && !last->stands && !memcmp(&last->key, &key, sizeof(key)) &&
			!memcmp(&port_vk_shaders[key.shader].key, &draw->shape, sizeof(draw->shape)))
		{
			draw->pipeline = last->pipeline;
			return 0;
		}
	}
	shader = port_vk_shader_of(&draw->shape);
	if (shader < 0)
		return PORT_VKP_SHADER;
	key.shader = shader;
	draw->pipeline = port_vk_pixel_pipeline(&key);
	return draw->pipeline ? 0 : PORT_VKP_SHADER;
}

/* the images it draws on, up to date, and the pipeline */
static int port_vk_draw_targets(struct port_vk_draw *draw)
{
	struct port_pixel_state const *pixel = draw->pixel;
	int stage, reason;
	if (!draw->stencils && !draw->depth_only && !(draw->image = port_vk_image_of(draw->target, 1)))
		return PORT_VKP_OTHER;
	if ((draw->stencils || pixel->depth || pixel->stencil) &&
		(reason = draw->stencils ? port_vk_draw_stencils(draw) : port_vk_draw_depth(draw)) != 0)
		return reason;
	draw->drawn = draw->depth_only ? draw->depth : draw->image;
	if (!draw->drawn || (draw->image && !port_vk_bring_memory(draw->image)) ||
		(draw->depth && !port_vk_bring_memory(draw->depth)) ||
		(pixel->stencil && !port_vk_stencils_join(draw->depth)))
		return PORT_VKP_OTHER;
	/* a render target read as a texture whose image went for the target's
	   or the depth buffer's room */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (draw->textures[stage] && !draw->textures[stage]->used)
			return PORT_VKP_OTHER;
	if (draw->image && draw->depth && !port_vk_both_framebuffer(draw->image, draw->depth))
		return PORT_VKP_OTHER;
	return port_vk_draw_pipeline(draw);
}

/* the draw's pipeline and states, as far as the command buffer does not hold
   them already (commands.h) */
static void port_vk_draw_set(struct port_vk_draw const *draw, VkRect2D const *scissor)
{
	/* The viewport is as large as every device takes, whatever the target's
	   size: a card cuts a triangle that passes its viewport's edge and makes
	   new corners there, which the software path does not. Both paths clip
	   triangles at the guard lines, a pixel inside the viewport, unless a
	   corner has a nonpositive w or a nonfinite coordinate.
	   The viewport is the same at every draw, so the scissor alone tells */
	float const half = (float)PORT_HOST_VIEWPORT_HALF;
	VkViewport const view = { -half, -half, 2.0f * half, 2.0f * half, 0.0f, 1.0f };
	if (!port_vk_kept_state.pipeline_set || port_vk_kept_state.pipeline != draw->pipeline)
	{
		vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, draw->pipeline);
		port_vk_kept_state.pipeline = draw->pipeline;
		port_vk_kept_state.pipeline_set = 1;
		port_vk_kept_state.blend_set = 0;
	}
	if (!port_vk_kept_state.view_set || memcmp(&port_vk_kept_state.scissor, scissor, sizeof(*scissor)) != 0)
	{
		vkCmdSetViewport(port_vk_commands, 0, 1, &view);
		vkCmdSetScissor(port_vk_commands, 0, 1, scissor);
		port_vk_kept_state.scissor = *scissor;
		port_vk_kept_state.view_set = 1;
	}
	if (port_vk_corner_mode != PORT_VK_OWN && !port_vk_kept_state.numbers_set)
	{
		VkDeviceSize const at = port_vk_numbers_at(PORT_VK_PART);
		if (port_vk_corner_mode == PORT_VK_CHIP)
			vkCmdBindVertexBuffers(port_vk_commands, 0, 1, &port_vk_vertex_buffer, &at);
		else
			vkCmdBindIndexBuffer(port_vk_commands, port_vk_vertex_buffer, at, VK_INDEX_TYPE_UINT32);
		port_vk_kept_state.numbers_set = 1;
	}
	if (!port_vk_kept_state.blend_set ||
		memcmp(port_vk_kept_state.blend, draw->blend_color, sizeof(draw->blend_color)) != 0 ||
		memcmp(port_vk_kept_state.stencil, draw->stencil, sizeof(draw->stencil)) != 0)
	{
		vkCmdSetBlendConstants(port_vk_commands, draw->blend_color);
		vkCmdSetStencilCompareMask(port_vk_commands, VK_STENCIL_FACE_FRONT_AND_BACK, draw->stencil[0]);
		vkCmdSetStencilWriteMask(port_vk_commands, VK_STENCIL_FACE_FRONT_AND_BACK, draw->stencil[1]);
		vkCmdSetStencilReference(port_vk_commands, VK_STENCIL_FACE_FRONT_AND_BACK, draw->stencil[2]);
		memcpy(port_vk_kept_state.blend, draw->blend_color, sizeof(draw->blend_color));
		memcpy(port_vk_kept_state.stencil, draw->stencil, sizeof(draw->stencil));
		port_vk_kept_state.blend_set = 1;
	}
}

/* the images the draw writes and reads, each in the layout that needs */
static void port_vk_draw_layouts(struct port_vk_draw const *draw)
{
	int stage;
	if (draw->image)
		port_vk_layout(draw->image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	if (draw->depth)
		port_vk_layout(draw->depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
	if (draw->stencils)
		draw->depth->changes = ++port_vk_change_clock;
	/* (a copy of a target read as a texture may have moved it since) */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (draw->textures[stage] && draw->textures[stage]->target)
			port_vk_layout(draw->textures[stage]->target, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

/* the draw's constants, beside those of the draw before, for port_vk_held_takes to compare */
static void port_vk_draw_uniforms(struct port_vk_draw const *draw)
{
	float *uniforms;
	port_vk_uniforms_now ^= 1;
	uniforms = port_vk_uniforms[port_vk_uniforms_now];
	port_vk_pixel_uniforms(draw->pixel, draw->textures, uniforms);
	if (port_vk_light)
		port_vk_light_numbers(draw->pixel, &draw->shape, draw->textures, uniforms);
	if (draw->shape.stipple)
		memcpy(uniforms + 4 * PORT_U_STIPPLE, draw->stipple, sizeof(draw->stipple));
}

/* where a draw's next triangles go in the current part, and what they take there */
struct port_vk_draw_room
{
	size_t at, limit;             /* where their corners begin and the end they may not pass, in bytes from the part's start */
	uint32_t first;               /* first corner, or first entry in the list of corner numbers */
	uint32_t corners;             /* the corners of the command, once they are written */
};

/* Finds room for the draw's next triangles. Returns 0 where the part has none for one more.
   Corners start on a whole step from the part's start (a clear's, 8 floats each, may lie before them), so that the vertex
   shader finds a corner from its number alone. A step is a triangle's record in the exact way, whose first corner's number
   is three times the triangle's, and one corner in the lighter way. */
static int port_vk_draw_find_room(struct port_vk_draw_room *room, struct port_vk_light_writer const *writer)
{
	size_t step = PORT_VULKAN_TRIANGLE_FLOATS * sizeof(float), number;
	unsigned most = 1;            /* the steps that one triangle may take */
	if (port_vk_light)
	{
		step = writer->step * sizeof(float);
		most = PORT_VK_LIGHT_MOST;
		if (port_vk_corner_mode != PORT_VK_OWN &&
			port_vk_number_count + PORT_VK_LIGHT_MOST > PORT_VULKAN_NUMBER_BYTES / sizeof(uint32_t))
			return 0;
	}
	number = (port_vk_vertex_used + step - 1) / step;
	room->at = number * step;
	room->limit = port_vk_vertex_limit();
	room->first = port_vk_corner_mode != PORT_VK_OWN ? port_vk_number_count : (uint32_t)(port_vk_light ? number : 3 * number);
	room->corners = 0;
	return room->at + most * step <= room->limit;
}

/* Write as many triangles as fit and return the input count consumed.
   Shared draws use the corner numbers as indices, chip draws as vertex
   inputs. Own draws only use the count. A cut can double the output. */
static unsigned port_vk_draw_light(struct port_vk_draw const *draw, unsigned first, struct port_vk_draw_room *room)
{
	unsigned char *const buffer = (unsigned char *)port_vk_vertex_floats;
	unsigned char *const part = buffer + port_vk_corners_at(PORT_VK_PART);
	uint32_t *const numbers = (uint32_t *)(void *)(buffer + port_vk_numbers_at(PORT_VK_PART));
	size_t const corner_bytes = draw->writer.step * sizeof(float);
	uint32_t const before = port_vk_number_count;
	struct port_vk_light_out out = { (float *)(void *)(part + room->at), (uint32_t)(room->at / corner_bytes),
		(uint32_t)(room->limit / corner_bytes), numbers + before, numbers + PORT_VULKAN_NUMBER_BYTES / sizeof(*numbers),
		&draw->writer };
	unsigned const some = port_vk_record_lights(draw->pixel, draw->triangles ? draw->triangles + first : NULL, draw->vertices,
		draw->used, draw->places ? draw->places + first : NULL, draw->count - first, &out);
	port_vk_vertex_used = out.next * corner_bytes;
	port_vk_number_count = (uint32_t)(out.numbers - numbers);
	room->corners = port_vk_corner_mode == PORT_VK_OWN ? out.next - room->first : port_vk_number_count - before;
	return some;
}

/* Writes as many triangles as fit in the exact path, starting at FIRST.
   Writes one record per triangle, advances the vertex buffer and sets
   room->corners to the number of corners written. Returns the number
   of triangles written. */
static unsigned port_vk_draw_exact(struct port_vk_draw const *draw, struct port_vk_recording *recording, unsigned first,
	struct port_vk_draw_room *room)
{
	size_t const triangle_bytes = PORT_VULKAN_TRIANGLE_FLOATS * sizeof(float);
	size_t const most = (room->limit - room->at) / triangle_bytes;
	unsigned const some = draw->count - first > most ? (unsigned)most : draw->count - first;
	float *corners = port_vk_vertex_floats + (port_vk_corners_at(PORT_VK_PART) + room->at) / sizeof(float);
	if (draw->triangles)
		port_vk_record_triangles(recording, draw->triangles + first, some, corners, room->at / sizeof(float));
	else
		port_vk_record_places(recording, draw->vertices, draw->places + first, some, corners, room->at / sizeof(float));
	port_vk_vertex_used = room->at + (size_t)some * triangle_bytes;
	room->corners = 3 * some;
	return some;
}

/* A command for the draw's triangles, whose corners lie in ROOM. With merging on it is held back for
   like draws that may follow. A visibility test's command goes at once, between its query's two ends. */
static void port_vk_draw_command(struct port_vk_draw const *draw, VkRect2D const *scissor, VkDescriptorSet const *set,
	struct port_vk_draw_room const *room)
{
	int const query = port_vk_query_reserve(draw->serial);
	int stage;
	port_vk_pass_on(draw->image, draw->depth);
	port_vk_held_give();
	port_vk_clears_before_reads((draw->shape.blend ? VK_IMAGE_ASPECT_COLOR_BIT : 0) |
		(draw->shape.depth_read ? VK_IMAGE_ASPECT_DEPTH_BIT : 0));
	port_vk_draw_set(draw, scissor);
	vkCmdBindDescriptorSets(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, port_vk_pixel_layout, 0, 1, set, 0, NULL);
	if (query >= 0)
		vkCmdBeginQuery(port_vk_commands, port_vk_query_pool, (uint32_t)query, VK_QUERY_CONTROL_PRECISE_BIT);
	port_vk_held.first = room->first;
	port_vk_held.count = room->corners;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_vk_held.views[stage] = draw->textures[stage] ? draw->textures[stage]->view : VK_NULL_HANDLE;
		port_vk_held.samplers[stage] = draw->samplers[stage];
	}
	if (query >= 0 || !port_vk_merging)
		port_vk_held_give();
	if (query >= 0)
		vkCmdEndQuery(port_vk_commands, port_vk_query_pool, (uint32_t)query);
}

/* Records as many input triangles starting at FIRST as the corner buffer
   can hold. Writes their corners and records a command or extends the
   pending command (like_draws.h).
   Returns the number of input triangles consumed. The lighter path can
   produce two output triangles from one input triangle.
   Returns 0 to retry at FIRST after making room in the rings or queries,
   or -1 if recording cannot continue. */
static int port_vk_draw_some(struct port_vk_draw const *draw, struct port_vk_recording *recording, unsigned first)
{
	struct port_vk_draw_room room;
	unsigned some;
	VkRect2D const scissor = { { (int32_t)draw->x0, (int32_t)draw->y0 }, { draw->x1 - draw->x0, draw->y1 - draw->y0 } };
	VkDescriptorSet set;
	size_t const uniform_bytes = port_vk_uniform_size(draw->shape.stipple);
	int merged;
	if (draw->serial && port_vk_queries_full())
		return port_vk_flush(PORT_DRAIN_QUERIES) && port_vk_begin() ? 0 : -1;
	if (!port_vk_draw_find_room(&room, &draw->writer) || port_vk_uniform_used >= PORT_VULKAN_UNIFORM_SLOTS)
		return port_vk_ring_turn() && port_vk_begin() ? 0 : -1;
	/* the layouts first: a change of one closes the pass and gives the
	   command held back */
	port_vk_draw_layouts(draw);
	port_vk_draw_uniforms(draw);
	merged = !draw->serial && port_vk_held_takes(draw->pipeline, &scissor, draw->blend_color, draw->stencil, draw->image,
		draw->depth, draw->textures, draw->samplers, room.first, uniform_bytes);
	if (!merged && !port_vk_pixel_set(draw->textures, draw->samplers, draw->image ? draw->image->view : VK_NULL_HANDLE,
		draw->image && draw->depth ? draw->depth->depth_view : VK_NULL_HANDLE, uniform_bytes, &set))
	{
		/* (the held command's constants stay the ones to compare) */
		port_vk_uniforms_now ^= 1;
		return -1;
	}
	some = port_vk_light ? port_vk_draw_light(draw, first, &room) : port_vk_draw_exact(draw, recording, first, &room);
	if (merged)
	{
		port_vk_held.count += room.corners;
		port_vk_merge_counts[1]++;
		port_vk_merge_counts[2] += room.corners / 3;
	}
	else
		port_vk_draw_command(draw, &scissor, &set, &room);
	return (int)some;
}

/* whether the memory gets the draw's pixels too, from the software path, for the check to compare. An image of stencil
   bytes keeps no copy of the memory: its depth buffer's image does */
static int port_vk_draw_checked(struct port_vk_draw const *draw)
{
	return (draw->stencils ? draw->depth : draw->drawn)->shadow != NULL;
}

/* A later part can lack a descriptor set after the first part has gone
   to the card. Return the number of triangles already drawn, negated. */
static int port_vk_draw_record(struct port_vk_draw *draw)
{
	struct port_vk_recording recording;
	unsigned first = 0;
	int some = 0;
	if (draw->x1 > draw->drawn->width)
		draw->x1 = draw->drawn->width;
	if (draw->y1 > draw->drawn->height)
		draw->y1 = draw->drawn->height;
	port_vk_word_color(draw->pixel->blend_color, draw->blend_color);
	draw->stencil[0] = draw->pixel->stencil_mask;
	draw->stencil[1] = draw->pixel->stencil_write_mask;
	draw->stencil[2] = draw->pixel->stencil_reference;
	/* Only the exact writer uses the texture planes and counts triangles past level zero. */
	if (!port_vk_light)
		port_vk_recording_begin(&recording, draw->pixel, draw->shape.depth, 1);
	else
		draw->writer = port_vk_light_writer(&draw->shape);
	if (draw->x0 < draw->x1 && draw->y0 < draw->y1)
	{
		while (first < draw->count && port_vulkan_state > 0)
		{
			some = port_vk_draw_some(draw, &recording, first);
			if (some < 0)
				break;
			first += (unsigned)some;
		}
	}
	port_vk_pipeline_used(port_vk_pipeline_last);
	/* (with the check the software path counts them) */
	if (!port_vk_light && !port_vk_draw_checked(draw))
		port_pixel_counts.past_level0 += recording.past_level0;
	if (port_vulkan_state <= 0)
		return 0;
	return some < 0 ? -(int)first : 1;
}

/* The draw by the backend. Return 0 when the software path has to do it
   (the reason is counted if the backend stays on), 1 when done, 2 when
   done with the check and the caller draws the same in memory.
   Pass a partial draw's negative count on to the caller. */
static int port_vk_draw_done(struct port_vk_draw *draw, DWORD mask)
{
	/* Keep this scratch copy outside the zero-initialized draw. Only a
	   depth-only pass needs a copy and it overwrites the whole state. */
	struct port_pixel_state reduced;
	int reason = PORT_VKP_OTHER, done = 0;
	draw->write = port_vk_color_writes(mask);
	draw->depth_only = draw->write == 0 && (draw->pixel->depth || draw->pixel->stencil);
	draw->serial = port_visibility_serial();
	port_time_enter(PORT_TIME_RECORD);
	pthread_mutex_lock(&port_vulkan_lock);
	port_vk_draw_now++;
	draw->stencils = port_vulkan_state > 0 && port_vk_draw_covers(draw);
	if (port_vk_fixed_state < 0)
		port_vk_fixed_state_read();
	if (port_vulkan_state > 0 && draw->target->width <= PORT_HOST_VIEWPORT_HALF &&
		draw->target->height <= PORT_HOST_VIEWPORT_HALF && port_vk_pixel_draw_ready() &&
		(!draw->serial || port_vk_queries_ready()) && (reason = port_vk_draw_shape(draw, &reduced)) == 0 &&
		(reason = port_vk_draw_targets(draw)) == 0)
	{
		reason = PORT_VKP_OTHER;
		if (port_vk_begin() && port_vk_nothing_ready() && (done = port_vk_draw_record(draw)) != 0)
		{
			int const checked = port_vk_draw_checked(draw);
			if (checked && done > 0)
				done = 2;
			reason = PORT_VKP_DRAWN;
			if (!checked && draw->image)
				draw->image->image_newer = 1;
			if (!checked && draw->depth)
				draw->depth->image_newer = 1;
			port_vk_stipple_draws += draw->shape.stipple != 0;
			port_vk_pixel_count[PORT_VKP_DEPTH_ONLY] += (unsigned long)draw->depth_only;
		}
	}
	if (done || port_vulkan_state > 0)
		port_vk_pixel_count[reason]++;
	pthread_mutex_unlock(&port_vulkan_lock);
	port_time_leave();
	return done;
}

int port_vulkan_pixel_draw(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel)
{
	struct port_vk_draw draw = { .target = target, .triangles = triangles, .count = count, .x0 = x0, .y0 = y0, .x1 = x1,
		.y1 = y1, .pixel = pixel };
	return port_vk_draw_done(&draw, mask);
}

/* the same draw from its vertices and its triangles' places */
int port_vulkan_pixel_draw_places(struct port_target const *target, struct port_vertex_out const *vertices, unsigned used,
	unsigned const (*places)[3], unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask,
	struct port_pixel_state const *pixel)
{
	struct port_vk_draw draw = { .target = target, .vertices = vertices, .places = places, .used = used, .count = count,
		.x0 = x0, .y0 = y0, .x1 = x1, .y1 = y1, .pixel = pixel };
	return port_vk_draw_done(&draw, mask);
}

/* the kept copy of a target's rows x0 to x1, y0 to y1 from its memory */
static void port_vk_shadow_rows(struct port_vulkan_image *image, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
	unsigned char const *memory = port_video_pointer(image->physical);
	DWORD row, column;
	if (x1 > image->width)
		x1 = image->width;
	if (y1 > image->height)
		y1 = image->height;
	for (row = y0; row < y1 && x0 < x1; row++)
	{
		size_t at = (size_t)row * image->pitch + (size_t)x0 * 4;
		/* a swizzled target's pixels from their swizzled places */
		if (image->swizzled)
			for (column = x0; column < x1; column++)
				((DWORD *)(image->shadow + (size_t)row * image->pitch))[column] =
					((DWORD const *)memory)[port_swizzle(column, row, image->width, image->height)];
		else
			memcpy(image->shadow + at, memory + at, (size_t)(x1 - x0) * 4);
	}
}

void port_vulkan_software_drew(struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1,
	struct port_pixel_state const *pixel)
{
	struct port_vulkan_image *image;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		image = port_vk_image_of(target, 0);
		if (!image)
			image = port_vk_depth_under(target);     /* (its stencil bytes were drawn: stencil_bytes.h) */
		if (image && image->shadow)
			port_vk_shadow_rows(image, x0, y0, x1, y1);
		if (pixel && (pixel->depth || pixel->stencil) && pixel->depth_bits)
		{
			struct port_target depth_target;
			port_vk_depth_target(pixel, &depth_target);
			image = port_vk_image_of(&depth_target, 0);
			if (image && image->shadow)
				port_vk_shadow_rows(image, x0, y0, x1, y1);
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_pixel_counts(unsigned long counts[PORT_VULKAN_PIXEL_COUNTS])
{
	memcpy(counts, port_vk_pixel_count, sizeof(port_vk_pixel_count));
}

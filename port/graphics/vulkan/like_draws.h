/* port/graphics/vulkan/like_draws.h: whether a draw goes on in the command before
   it, what a draw that writes no colour may leave out, and a draw's states as a
   pipeline's key.
   Part of graphics_vulkan.c. */

/* Can this draw extend the pending command (commands.h)? Its vertices
   must immediately follow the pending ones in the buffer. The render pass,
   recorded state, texture views, samplers and uniform data must all match. */
static int port_vk_held_takes(VkPipeline pipeline, VkRect2D const *scissor, float const blend[4],
	uint32_t const stencil[3], struct port_vulkan_image const *image, struct port_vulkan_image const *depth,
	struct port_vulkan_texture *const textures[], VkSampler const samplers[], uint32_t first_vertex)
{
	int stage;
	if (!port_vk_held.count || !port_vk_merging ||
		port_vk_open_colour != image || port_vk_open_depth != depth ||
		first_vertex != port_vk_held.first + port_vk_held.count ||
		!port_vk_kept_state.pipeline_set || port_vk_kept_state.pipeline != pipeline ||
		!port_vk_kept_state.view_set || memcmp(&port_vk_kept_state.scissor, scissor, sizeof(*scissor)) != 0 ||
		!port_vk_kept_state.blend_set || memcmp(port_vk_kept_state.blend, blend, 4 * sizeof(float)) != 0 ||
		memcmp(port_vk_kept_state.stencil, stencil, 3 * sizeof(uint32_t)) != 0)
		return 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (port_vk_held.views[stage] != (textures[stage] ? textures[stage]->view : VK_NULL_HANDLE) ||
			port_vk_held.samplers[stage] != samplers[stage])
			return 0;
	return memcmp(port_vk_uniforms[0], port_vk_uniforms[1], sizeof(port_vk_uniforms[0])) == 0;
}

/* Copies the pixel state and disables work unnecessary for a depth-only pass. Blending has no effect.
   Keeps the pixel program and texture reads when an alpha test or alpha kill can
   discard a pixel before it updates depth or stencil. */
static void port_vk_reduce(struct port_pixel_state const *pixel, struct port_pixel_state *reduced)
{
	int stage;
	*reduced = *pixel;
	reduced->blend = 0;
	if (!reduced->alpha_test && !reduced->kill)
	{
		reduced->program = 0;
		reduced->fog = 0;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			reduced->samplers[stage].on = 0;
	}
}

/* the texture modes that read a texel */
static int port_vk_mode_reads(DWORD mode)
{
	return mode == 1 || mode == 2 || mode == PORT_VK_BUMP_ENV_MAP || port_pixel_mode_looks_up(mode);
}

/* the pipeline's states of a draw, but for its shader. pass: 0 the colour
   image's, 1 with the depth buffer, 2 the depth buffer's alone, 3 the depth
   buffer's stencil bytes with it; write: the colour channels written; over_w:
   the depth buffer holds one over the word (the lighter way), so the nearer is
   the larger there, and each compare of less becomes one of greater */
static void port_vk_states_of(struct port_pixel_state const *pixel, int pass, VkFlags write, int over_w,
	struct port_vulkan_pipeline_key *key)
{
	/* Indexed by the Vulkan comparison from port_vk_compare. */
	enum { never, less, equal, less_equal, greater, not_equal, greater_equal };
	static uint32_t const reversed_compare[] = {
		[never] = never,
		[less] = greater,
		[equal] = equal,
		[less_equal] = greater_equal,
		[greater] = less,
		[not_equal] = not_equal,
		[greater_equal] = less_equal,
		[VK_COMPARE_OP_ALWAYS] = VK_COMPARE_OP_ALWAYS
	};
	memset(key, 0, sizeof(*key));
	key->pass = pass;
	key->write = pass == 3 ? 1 : write;  /* (the bytes are the only channel, the first) */
	/* the blend as the pipeline's state, where the shader does not do it
	   itself (port_vk_blend_reads) */
	if (pixel->blend && !port_vk_blend_reads)
	{
		key->blend = 1;
		key->source = port_vk_blend_factor(pixel->source_factor);
		key->destination = port_vk_blend_factor(pixel->destination_factor);
		key->operation = port_vk_blend_operation(pixel->operation);
	}
	if (pixel->depth)
	{
		key->depth_test = 1;
		key->depth_write = pixel->writes_depth != 0;
		key->depth_compare = port_vk_compare(pixel->depth_function);
		if (over_w)
			key->depth_compare = reversed_compare[key->depth_compare];
	}
	if (pixel->stencil)
	{
		key->stencil = 1;
		key->stencil_compare = port_vk_compare(pixel->stencil_function);
		key->stencil_fail = port_vk_stencil_operation(pixel->stencil_fail);
		key->stencil_depth_fail = port_vk_stencil_operation(pixel->stencil_depth_fail);
		key->stencil_pass = port_vk_stencil_operation(pixel->stencil_pass);
	}
}

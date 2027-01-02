/* port/graphics/vulkan/draw_states.h: the game's numbers for blending, depth and
   stencil tests as Vulkan's, a pipeline made of a shape and such states, and the
   one sampler of the exact way.
   Part of graphics_vulkan.c. */

/* Returns the shared default sampler, creating it on first use, or VK_NULL_HANDLE if creation fails.
   It fetches the nearest texel and clamps at the edges. The shader handles filtering, addressing and
   border color (graphics_shader_texture.c). Lighter shading can replace the sampler per stage (light_reads.h). */
static VkSampler port_vk_sampler(void)
{
	VkSamplerCreateInfo info;
	if (port_vk_the_sampler)
		return port_vk_the_sampler;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	info.magFilter = VK_FILTER_NEAREST;
	info.minFilter = VK_FILTER_NEAREST;
	info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
	info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	info.maxAnisotropy = 1.0f;
	info.minLod = 0.0f;
	info.maxLod = (float)PORT_SAMPLER_LEVELS;
	info.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
	if (vkCreateSampler(port_vk_device, &info, NULL, &port_vk_the_sampler) != VK_SUCCESS)
		return port_vk_the_sampler = VK_NULL_HANDLE;
	return port_vk_the_sampler;
}

/* ---- the blend, the depth and the stencil state ---- */

/* a blend factor (the public OpenGL numbers render_state_set_blend_mode's tables hold,
   as graphics_pixel.c's port_factor reads them; any other is one) */
static uint32_t port_vk_blend_factor(DWORD factor)
{
	switch (factor)
	{
	case 0: return VK_BLEND_FACTOR_ZERO;
	case 0x300: return VK_BLEND_FACTOR_SRC_COLOR;
	case 0x301: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
	case 0x302: return VK_BLEND_FACTOR_SRC_ALPHA;
	case 0x303: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	case 0x304: return VK_BLEND_FACTOR_DST_ALPHA;
	case 0x305: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
	case 0x306: return VK_BLEND_FACTOR_DST_COLOR;
	case 0x307: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
	case 0x308: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
	case 0x8001: return VK_BLEND_FACTOR_CONSTANT_COLOR;
	case 0x8002: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
	case 0x8003: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
	case 0x8004: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
	default: return VK_BLEND_FACTOR_ONE;
	}
}

/* a blend operation (min, max, the two subtractions; any other adds) */
static uint32_t port_vk_blend_operation(DWORD operation)
{
	switch (operation)
	{
	case 0x8007: return VK_BLEND_OP_MIN;
	case 0x8008: return VK_BLEND_OP_MAX;
	case 0x800a: return VK_BLEND_OP_SUBTRACT;
	case 0x800b: return VK_BLEND_OP_REVERSE_SUBTRACT;
	default: return VK_BLEND_OP_ADD;
	}
}

/* a compare function: the game's 0x200 to 0x207 are Vulkan's 0 to 7 in
   the same order; any other passes always, as port_compare has it */
static uint32_t port_vk_compare(DWORD function)
{
	return function >= PORT_SHADER_COMPARE_NEVER && function <= D3DCMP_ALWAYS ?
		function - PORT_SHADER_COMPARE_NEVER : VK_COMPARE_OP_ALWAYS;
}

/* Translates the game's stencil operation to Vulkan's. Unknown operations keep the
   current value, as in port_pixel_stencil_word. */
static uint32_t port_vk_stencil_operation(DWORD operation)
{
	switch (operation)
	{
	case D3DSTENCILOP_REPLACE: return VK_STENCIL_OP_REPLACE;
	case 0: return VK_STENCIL_OP_ZERO;
	case 0x1e02: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
	case 0x1e03: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
	case 0x150a: return VK_STENCIL_OP_INVERT;
	case 0x8507: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
	case 0x8508: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
	default: return VK_STENCIL_OP_KEEP;
	}
}

/* Builds a pipeline from module and the states in key. Returns 1 on success and
   puts the pipeline in *out. The shader field in key is ignored. The lighter vertex shader uses the same
   shape as the fragment shader, including for pipelines made ahead.
   Any thread may call this once the pixel stage's layouts and
   the device's render passes are ready. */
static int port_vk_make_key_pipeline(VkShaderModule module, struct port_shader_key const *shape,
	struct port_vulkan_pipeline_key const *key, VkPipeline *out)
{
	VkShaderModule vertex = port_vk_pixel_vertex;
	int made;
	VkPipelineColorBlendAttachmentState blend_state;
	VkPipelineDepthStencilStateCreateInfo depth_state;
	int const has_color = key->pass != PORT_VK_PASS_DEPTH;
	int const has_depth = key->pass != PORT_VK_PASS_COLOR;
	VkRenderPass const pass = key->pass == PORT_VK_PASS_STENCIL_BYTES ? port_vk_stencil_pass :
		port_vk_passes[has_color ? PORT_VK_KEPT : PORT_VK_ABSENT][has_depth ? PORT_VK_KEPT : PORT_VK_ABSENT];
	memset(&blend_state, 0, sizeof(blend_state));
	blend_state.blendEnable = key->blend;
	blend_state.srcColorBlendFactor = blend_state.srcAlphaBlendFactor = key->source;
	blend_state.dstColorBlendFactor = blend_state.dstAlphaBlendFactor = key->destination;
	blend_state.colorBlendOp = blend_state.alphaBlendOp = key->operation;
	blend_state.colorWriteMask = key->write;
	memset(&depth_state, 0, sizeof(depth_state));
	depth_state.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	depth_state.depthTestEnable = key->depth_test;
	depth_state.depthWriteEnable = key->depth_write;
	depth_state.depthCompareOp = key->depth_compare;
	depth_state.stencilTestEnable = key->stencil;
	depth_state.front.failOp = key->stencil_fail;
	depth_state.front.passOp = key->stencil_pass;
	depth_state.front.depthFailOp = key->stencil_depth_fail;
	depth_state.front.compareOp = key->stencil_compare;
	depth_state.back = depth_state.front;
	depth_state.maxDepthBounds = 1.0f;
	/* a shader with the early depth test reads the depth
	   buffer's input attachment in the order the pixels are drawn */
	if (has_color && has_depth && shape->depth_read)
		depth_state.flags = VK_PIPELINE_DEPTH_STENCIL_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT;
	if (shape->light)
	{
		/* A worker can be here too. Keep this module local and leave the
		   drawing thread's time counters alone. */
		size_t count = 0;
		uint32_t *words = port_shader_light_vertex(shape, &count, port_vk_corner_mode == PORT_VK_CHIP);
		VkShaderModuleCreateInfo info = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
			.codeSize = count * sizeof(*words), .pCode = words };
		made = words && !port_vk_unresponsive() && vkCreateShaderModule(port_vk_device, &info, NULL, &vertex) == VK_SUCCESS;
		free(words);
		if (!made)
			return 0;
	}
	made = port_vk_make_pipeline_with(vertex, module, port_vk_pixel_layout, 0, &blend_state,
		has_depth ? &depth_state : NULL, pass, 1, out);
	if (shape->light)
		__atomic_load_n(&vkDestroyShaderModule, __ATOMIC_ACQUIRE)(port_vk_device, vertex, NULL);
	return made;
}

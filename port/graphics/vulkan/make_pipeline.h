/* port/graphics/vulkan/make_pipeline.h: a pipeline asked of the driver.
   Part of graphics_vulkan.c. */

/* the corners as a pipeline reads them */
struct port_vk_pipeline_corners
{
	VkVertexInputBindingDescription binding;
	VkVertexInputAttributeDescription attributes[PORT_VULKAN_CORNER_VECTORS];
	VkPipelineVertexInputStateCreateInfo state;
};

/* corners of so many four-float vectors, each an input at its own location, in order; 0: none, as the pixel stage's
   vertex shader reads the corners' buffer itself, with a number at location 0 in chip mode */
static void port_vk_pipeline_corners_of(uint32_t vectors, struct port_vk_pipeline_corners *out)
{
	uint32_t i;
	int const numbered = !vectors && port_vk_corner_mode == PORT_VK_CHIP;
	if (numbered)
		vectors = 1;
	if (vectors > PORT_VULKAN_CORNER_VECTORS)
		vectors = PORT_VULKAN_CORNER_VECTORS;
	out->binding.binding = 0;
	out->binding.stride = vectors * 4 * sizeof(float);
	out->binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
	for (i = 0; i < vectors; i++)
	{
		out->attributes[i].location = i;
		out->attributes[i].binding = 0;
		out->attributes[i].format = VK_FORMAT_R32G32B32A32_SFLOAT;
		out->attributes[i].offset = i * 4 * sizeof(float);
	}
	if (numbered)
	{
		out->binding.stride = sizeof(uint32_t);
		out->attributes[0].format = PORT_VK_NUMBER_FORMAT;
	}
	memset(&out->state, 0, sizeof(out->state));
	out->state.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	out->state.vertexBindingDescriptionCount = vectors ? 1 : 0;
	out->state.pVertexBindingDescriptions = vectors ? &out->binding : NULL;
	out->state.vertexAttributeDescriptionCount = vectors;
	out->state.pVertexAttributeDescriptions = vectors ? out->attributes : NULL;
}

static int port_vk_make_lost;            /* one said that the device is lost */
static __thread int port_vk_make_short;  /* The last failed pipeline request on this thread ran out of memory. */

#ifdef PORT_ANDROID_APP
static void port_vk_pipeline_made(void) { port_android_program_made(); }
#else
static void port_vk_pipeline_made(void) {}
#endif

/* Ask the driver to create the pipeline. Return 1 on success or 0 with *out cleared. */
static int port_vk_ask_driver_for_pipeline(VkGraphicsPipelineCreateInfo const *info, VkPipeline *out)
{
	VkPipelineCache code = port_vk_code_none ? VK_NULL_HANDLE : port_vk_code;
	VkResult made = port_vk_unresponsive() ? VK_TIMEOUT : vkCreateGraphicsPipelines(port_vk_device, code, 1, info, NULL, out);
	if (made != VK_SUCCESS || port_vk_unresponsive())
	{
		*out = VK_NULL_HANDLE;
		/* (for the threads that make them ahead) */
		if (made == VK_ERROR_DEVICE_LOST)
			__atomic_store_n(&port_vk_make_lost, 1, __ATOMIC_RELAXED);
		port_vk_make_short = made == VK_ERROR_OUT_OF_HOST_MEMORY || made == VK_ERROR_OUT_OF_DEVICE_MEMORY;
		return 0;
	}
	if (port_vk_code_none)
		return 1;
	port_vk_pipeline_made();
	port_vk_code_more();
	return 1;
}

/* Creates a graphics pipeline for the given render pass. Returns 1 with
   the pipeline in *out or 0 with *out set to VK_NULL_HANDLE.
   The caller supplies both shaders, the layout and the number of vectors
   per corner. blend_state selects blending and the color channels to write
   (red 1, green 2, blue 4, alpha 8). depth_state selects depth and stencil
   tests and is NULL for the color-only pass. per_draw lets each draw set
   the blend color, stencil masks and stencil reference. */
static int port_vk_make_pipeline_with(VkShaderModule vertex, VkShaderModule fragment, VkPipelineLayout layout,
	uint32_t vectors, VkPipelineColorBlendAttachmentState const *blend_state,
	VkPipelineDepthStencilStateCreateInfo const *depth_state, VkRenderPass pass, int per_draw, VkPipeline *out)
{
	/* The viewport and scissor are always dynamic. per_draw adds the blend and stencil values. */
	enum { PORT_VK_VIEWPORT_AND_SCISSOR = 2 };
	static uint32_t const dynamic_states[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
		VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
		VK_DYNAMIC_STATE_STENCIL_REFERENCE };
	/* the depth buffer's pass has no color image (the draws that write no color) */
	int const depth_alone = pass == port_vk_passes[PORT_VK_ABSENT][PORT_VK_KEPT];
	VkPipelineShaderStageCreateInfo const stages[2] = {
		{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = vertex, .pName = "main" },
		{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = fragment, .pName = "main" } };
	VkPipelineInputAssemblyStateCreateInfo const assembly = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
		.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST };
	VkPipelineViewportStateCreateInfo const viewport = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1 };
	VkPipelineRasterizationStateCreateInfo const raster = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_NONE, .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, .lineWidth = 1.0f,
		.depthClampEnable = (VkBool32)port_vk_clamps };   /* (vulkan/light_corners.h) */
	VkPipelineMultisampleStateCreateInfo const multisample = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
		.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT };
	VkPipelineColorBlendStateCreateInfo const blend = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .logicOp = VK_LOGIC_OP_COPY,
		.flags = port_vk_blend_reads && !depth_alone ?
			VK_PIPELINE_COLOR_BLEND_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_BIT_EXT : 0,
		.attachmentCount = depth_alone ? 0 : 1, .pAttachments = blend_state };
	VkPipelineDynamicStateCreateInfo const dynamic = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
		.dynamicStateCount = per_draw ? sizeof(dynamic_states) / sizeof(dynamic_states[0]) : PORT_VK_VIEWPORT_AND_SCISSOR,
		.pDynamicStates = dynamic_states };
	struct port_vk_pipeline_corners corners;
	VkGraphicsPipelineCreateInfo const info = { .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
		.stageCount = 2, .pStages = stages, .pVertexInputState = &corners.state, .pInputAssemblyState = &assembly,
		.pViewportState = &viewport, .pRasterizationState = &raster, .pMultisampleState = &multisample,
		.pDepthStencilState = depth_state, .pColorBlendState = &blend, .pDynamicState = &dynamic, .layout = layout,
		.renderPass = pass, .basePipelineIndex = -1 };
	port_vk_pipeline_corners_of(vectors, &corners);
	return port_vk_ask_driver_for_pipeline(&info, out);
}

/* Creates a pipeline for the color pass without blending. The mask selects
   the color channels to write. Returns 1 with the pipeline in *out or
   0 with *out set to VK_NULL_HANDLE. */
static int port_vk_make_pipeline(VkShaderModule vertex, VkShaderModule fragment, VkPipelineLayout layout,
	uint32_t vectors, VkFlags write, VkPipeline *out)
{
	VkPipelineColorBlendAttachmentState blend_state;
	int made;
	memset(&blend_state, 0, sizeof(blend_state));
	blend_state.colorWriteMask = write;
	port_time_enter(PORT_TIME_PIPELINE);
	made = port_vk_make_pipeline_with(vertex, fragment, layout, vectors, &blend_state, NULL,
		port_vk_passes[PORT_VK_KEPT][PORT_VK_ABSENT], 0, out);
	port_time_leave();
	return made;
}

/* Returns the pipeline for a clear that writes the color parts the mask names
   (the device's bits: red 1, green 2, blue 4, alpha 8), or VK_NULL_HANDLE if it
   could not be made. It is made once and kept. If there was no memory for it,
   the processor does this one clear. The next request for the same mask
   tries again. Any other failure turns the backend off. */
static VkPipeline port_vk_pipeline(VkFlags write)
{
	write &= 15;
	if (port_vk_pipelines[write])
		return port_vk_pipelines[write];
	if (!port_vk_make_pipeline(port_vk_vertex_shader, port_vk_fragment_shader, port_vk_pipeline_layout,
			PORT_VULKAN_CORNER_FLOATS / 4, write, &port_vk_pipelines[write]) && !port_vk_make_short)
		port_vk_save_images_and_disable("the host device did not make the drawing pipeline");
	return port_vk_pipelines[write];
}

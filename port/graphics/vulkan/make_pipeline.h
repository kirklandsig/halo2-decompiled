/* port/graphics/vulkan/make_pipeline.h: a pipeline asked of the driver */

/* a pipeline: the two shaders, the layout, the number of four-float
   vectors each corner has (each an input at its own location, in order),
   the blend and the colour parts written (the device's bits: red 1, green
   2, blue 4, alpha 8), the depth and stencil tests (NULL on the colour
   pass), the pass, and whether the blend colour and the stencil's masks
   and reference are set per draw; 1 when the host device made it */
static int port_vk_make_lost;            /* one said that the device is lost */
static int port_vk_make_pipeline_with(VkShaderModule vertex, VkShaderModule fragment, VkPipelineLayout layout,
	uint32_t vectors, VkPipelineColorBlendAttachmentState const *blend_state,
	VkPipelineDepthStencilStateCreateInfo const *depth_state, VkRenderPass pass, int per_draw, VkPipeline *out)
{
	VkResult made;
	VkPipelineShaderStageCreateInfo stages[2];
	VkVertexInputBindingDescription binding;
	VkVertexInputAttributeDescription attributes[PORT_VULKAN_CORNER_VECTORS];
	VkPipelineVertexInputStateCreateInfo input;
	VkPipelineInputAssemblyStateCreateInfo assembly;
	VkPipelineViewportStateCreateInfo viewport;
	VkPipelineRasterizationStateCreateInfo raster;
	VkPipelineMultisampleStateCreateInfo multisample;
	VkPipelineColorBlendAttachmentState blend_attachment;
	VkPipelineColorBlendStateCreateInfo blend;
	VkPipelineDynamicStateCreateInfo dynamic;
	VkGraphicsPipelineCreateInfo info;
	static uint32_t const dynamic_states[6] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
		VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
		VK_DYNAMIC_STATE_STENCIL_REFERENCE };
	int const depth_alone = pass == port_vk_passes[PORT_VK_ABSENT][PORT_VK_KEPT];
	uint32_t i;
	memset(stages, 0, sizeof(stages));
	for (i = 0; i < 2; i++)
	{
		stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stages[i].pName = "main";
	}
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vertex;
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = fragment;
	if (vectors > PORT_VULKAN_CORNER_VECTORS)
		vectors = PORT_VULKAN_CORNER_VECTORS;
	binding.binding = 0;
	binding.stride = vectors * 4 * sizeof(float);
	binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
	for (i = 0; i < vectors; i++)
	{
		attributes[i].location = i;
		attributes[i].binding = 0;
		attributes[i].format = VK_FORMAT_R32G32B32A32_SFLOAT;
		attributes[i].offset = i * 4 * sizeof(float);
	}
	memset(&input, 0, sizeof(input));
	input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	/* none for the pixel stage's pipelines (0 vectors: the
	   vertex shader reads the corners' buffer) */
	input.vertexBindingDescriptionCount = vectors ? 1 : 0;
	input.pVertexBindingDescriptions = vectors ? &binding : NULL;
	input.vertexAttributeDescriptionCount = vectors;
	input.pVertexAttributeDescriptions = vectors ? attributes : NULL;
	memset(&assembly, 0, sizeof(assembly));
	assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	memset(&viewport, 0, sizeof(viewport));
	viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	viewport.viewportCount = 1;
	viewport.scissorCount = 1;
	memset(&raster, 0, sizeof(raster));
	raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.cullMode = VK_CULL_MODE_NONE;
	raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
	raster.lineWidth = 1.0f;
	raster.depthClampEnable = (VkBool32)port_vk_clamps;   /* (vulkan/light_corners.h) */
	memset(&multisample, 0, sizeof(multisample));
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	blend_attachment = *blend_state;
	memset(&blend, 0, sizeof(blend));
	blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	blend.logicOp = VK_LOGIC_OP_COPY;
	if (port_vk_blend_reads && !depth_alone)
		blend.flags = VK_PIPELINE_COLOR_BLEND_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_BIT_EXT;
	/* the depth buffer's pass has no colour attachment (the
	   draws that write no colour) */
	blend.attachmentCount = depth_alone ? 0 : 1;
	blend.pAttachments = &blend_attachment;
	memset(&dynamic, 0, sizeof(dynamic));
	dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamic.dynamicStateCount = per_draw ? 6 : 2;
	dynamic.pDynamicStates = dynamic_states;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	info.stageCount = 2;
	info.pStages = stages;
	info.pVertexInputState = &input;
	info.pInputAssemblyState = &assembly;
	info.pViewportState = &viewport;
	info.pRasterizationState = &raster;
	info.pMultisampleState = &multisample;
	info.pDepthStencilState = depth_state;
	info.pColorBlendState = &blend;
	info.pDynamicState = &dynamic;
	info.layout = layout;
	info.renderPass = pass;
	info.basePipelineIndex = -1;
#ifdef __APPLE__
	made = vkCreateGraphicsPipelines(port_vk_device, port_vk_code_none ? VK_NULL_HANDLE : port_vk_code, 1, &info, NULL,
		out);
#else
	made = vkCreateGraphicsPipelines(port_vk_device, port_vk_code, 1, &info, NULL, out);
#endif
	if (made != VK_SUCCESS)
	{
		*out = VK_NULL_HANDLE;
		/* (for the threads that make them ahead) */
		if (made == VK_ERROR_DEVICE_LOST)
			__atomic_store_n(&port_vk_make_lost, 1, __ATOMIC_RELAXED);
		return 0;
	}
#ifdef __APPLE__
	if (port_vk_code_none)
		return 1;
#endif
#ifdef PORT_ANDROID_APP
	port_android_program_made();
#endif
	port_vk_code_more();
	return 1;
}

/* a pipeline on the colour pass with no blend, writing the colour parts
   the mask names */
static int port_vk_make_pipeline(VkShaderModule vertex, VkShaderModule fragment, VkPipelineLayout layout,
	uint32_t vectors, VkFlags write, VkPipeline *out)
{
	VkPipelineColorBlendAttachmentState blend_state;
	int made;
	memset(&blend_state, 0, sizeof(blend_state));
	blend_state.colorWriteMask = write & 15;
	/* the pipelines' time (graphics_time.c) */
	port_time_enter(PORT_TIME_PIPELINE);
	made = port_vk_make_pipeline_with(vertex, fragment, layout, vectors, &blend_state, NULL,
		port_vk_passes[PORT_VK_KEPT][PORT_VK_ABSENT], 0, out);
	port_time_leave();
	return made;
}

/* the pipeline that writes the colour parts the mask names (the device's
   bits: red 1, green 2, blue 4, alpha 8) */
static VkPipeline port_vk_pipeline(VkFlags write)
{
	write &= 15;
	if (port_vk_pipelines[write])
		return port_vk_pipelines[write];
	if (!port_vk_make_pipeline(port_vk_vertex_shader, port_vk_fragment_shader, port_vk_pipeline_layout, 2, write,
			&port_vk_pipelines[write]))
		port_vk_go_off("the host device did not make the drawing pipeline");
	return port_vk_pipelines[write];
}

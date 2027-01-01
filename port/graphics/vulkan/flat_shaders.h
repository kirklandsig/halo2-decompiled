/* Supplies both shaders and the corner buffer for single-color fills (channel_clear.h).
   See shaders.h for the pixel shader key and graphics_shader_fixed.c for the fill instructions.
   Part of graphics_vulkan.c. */

/* Creates a Vulkan shader module from SPIR-V words.
   Returns 1 with the module in *out on success. Returns 0 if words is NULL or
   the driver rejects the shader. Frees the supplied words even on failure. */
static int port_vk_shader(uint32_t *words, size_t count, VkShaderModule *out)
{
	VkShaderModuleCreateInfo info;
	int made;
	if (!words)
		return 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = count * sizeof(uint32_t);
	info.pCode = words;
	port_time_enter(PORT_TIME_PIPELINE);
	made = vkCreateShaderModule(port_vk_device, &info, NULL, out) == VK_SUCCESS;
	port_time_leave();
	free(words);
	return made;
}

/* Prepares the solid-color fill shaders, their pipeline layout and the
   corner buffer shared by all draws. It does this on first use.
   Returns 1 when all are ready. Failure disables the backend and returns 0. */
static int port_vk_drawing_ready(void)
{
	VkPipelineLayoutCreateInfo layout_info;
	VkDeviceSize const size = port_vk_corners_at(PORT_VK_PARTS);    /* all parts: where one past the last would start */
	/* The shaders of all draws but these clears read the corners as a storage buffer. */
	VkFlags const usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
		(port_vk_corner_mode == PORT_VK_SHARED ? VK_BUFFER_USAGE_INDEX_BUFFER_BIT : 0);
	VkMemoryRequirements requirements;
	void *mapped = NULL;
	uint32_t *vertex, *fragment;
	size_t vertex_count = 0, fragment_count = 0;
	int taken;
	if (port_vk_drawing)
		return port_vk_drawing > 0;
	port_vk_drawing = -1;
	vertex = port_shader_fill_vertex(&vertex_count);
	fragment = port_shader_fill_fragment(&fragment_count);
	taken = port_vk_shader(vertex, vertex_count, &port_vk_vertex_shader);
	taken = port_vk_shader(fragment, fragment_count, &port_vk_fragment_shader) && taken;
	if (!taken)
		return port_vk_save_images_and_disable("the host device did not take the port's shaders");
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_pipeline_layout) != VK_SUCCESS)
		return port_vk_save_images_and_disable("no pipeline layout");
	if (!port_vk_create_buffer(size, usage, &port_vk_vertex_buffer, &requirements))
		return port_vk_save_images_and_disable("no buffer for the corners");
	if ((!port_vk_allocate_written(&requirements, &port_vk_vertex_memory) &&
			!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
				&port_vk_vertex_memory)) ||
		!port_vk_bind_and_map(port_vk_vertex_buffer, port_vk_vertex_memory, size, &mapped))
		return port_vk_save_images_and_disable("no memory for the corners");
	port_vk_vertex_floats = mapped;
	port_vk_vertex_used = 0;
	port_vk_number_count = 0;
	port_vk_drawing = 1;
	return 1;
}

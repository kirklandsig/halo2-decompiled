/* port/graphics/vulkan/flat_shaders.h: a shader handed to the driver, and what filling
   with one colour takes (channel_clear.h): its two shaders, and the buffer all corners go through.
   Part of graphics_vulkan.c. */

/* Creates a shader module from the words supplied by graphics_shader.h.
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

/* the shaders, the layout and the corners' buffer, the first time a draw
   needs them; failure turns the backend off */
static int port_vk_drawing_ready(void)
{
	VkPipelineLayoutCreateInfo layout_info;
	VkBufferCreateInfo buffer_info;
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
	memset(&buffer_info, 0, sizeof(buffer_info));
	buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer_info.size = (VkDeviceSize)PORT_VULKAN_VERTEX_BYTES * PORT_VK_PARTS;
	/* the pixel stage's fragment shaders read a triangle's corners back
	   from it as a storage buffer */
	buffer_info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
	buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &buffer_info, NULL, &port_vk_vertex_buffer) != VK_SUCCESS)
		return port_vk_save_images_and_disable("no buffer for the corners");
	vkGetBufferMemoryRequirements(port_vk_device, port_vk_vertex_buffer, &requirements);
	if ((!port_vk_allocate_written(&requirements, &port_vk_vertex_memory) &&
			!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
				&port_vk_vertex_memory)) ||
		vkBindBufferMemory(port_vk_device, port_vk_vertex_buffer, port_vk_vertex_memory, 0) != VK_SUCCESS ||
		vkMapMemory(port_vk_device, port_vk_vertex_memory, 0, buffer_info.size, 0, &mapped) != VK_SUCCESS || !mapped)
		return port_vk_save_images_and_disable("no memory for the corners");
	port_vk_vertex_floats = mapped;
	port_vk_vertex_used = 0;
	port_vk_drawing = 1;
	return 1;
}

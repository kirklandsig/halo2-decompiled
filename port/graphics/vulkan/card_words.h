/* port/graphics/vulkan/card_words.h prepares the shared buffer and compute pipelines
   for pixel conversions on the card. It is part of graphics_vulkan.c.

   Start at port_vk_depth_words_ready to see what a depth conversion needs.
   port_vk_depth_words records the commands that pack depth and stencil into the
   game's words or extract depth as floats. pixel_order.h uses the same buffer
   to convert between rows and swizzled order.

   The carry buffer holds the pixels of targets that share console memory (carried_ranges.h).
   Copy the input from an image or the carry buffer to the start of the shared buffer.
   The shader writes its result after the input for a copy to an image or the carry buffer.
   If the drawing queue cannot run compute shaders, the conversion goes through host memory.
   stencil_bytes.h can still use the buffer to copy stencil bytes between images. */

/* the groups of the shader that a number of pixels takes */
#define PORT_VK_WORDS_GROUPS(pixels) (((pixels) + PORT_SHADER_WORDS_GROUP - 1) / PORT_SHADER_WORDS_GROUP)
#define PORT_VK_WORDS_GROUPS_MOST 65535u   /* what every card runs at once: an image of more goes through the memory */

/* Both conversion shaders take three 32-bit push constants (graphics_shader_fixed.c). */
enum { PORT_VK_WORDS_PUSH_COUNT = 3 };

/* Buffer space per workgroup, in 32-bit words. The input has one depth word and one stencil
   byte per pixel. The output needs one more word per pixel. Round up to whole workgroups. */
#define PORT_VK_WORDS_OF_PARTS (PORT_SHADER_WORDS_GROUP + PORT_SHADER_WORDS_GROUP / 4)
#define PORT_VK_WORDS_OF_ALL (PORT_VK_WORDS_OF_PARTS + PORT_SHADER_WORDS_GROUP)

/* Returns the buffer size in bytes for both the input and output of a depth conversion. */
PORT_VK_INLINE VkDeviceSize port_vk_depth_buffer_bytes(uint32_t groups)
{
	return (VkDeviceSize)groups * PORT_VK_WORDS_OF_ALL * sizeof(uint32_t);
}

/* what the shaders share, and the depth buffer's own, made at the first use
   (state 0 not tried yet, 1 ready, -1 none: the way through the memory is kept) */
static int port_vk_words_state;
static VkShaderModule port_vk_words_module;
static VkDescriptorSetLayout port_vk_words_set_layout;
static VkPipelineLayout port_vk_words_layout;
static VkPipeline port_vk_words_pipeline;
static VkDescriptorPool port_vk_words_pool;
static VkDescriptorSet port_vk_words_set;
static VkBuffer port_vk_words_buffer;
static VkDeviceMemory port_vk_words_memory;
static VkDeviceSize port_vk_words_size;

/* Returns 1 if the driver built the conversion pipeline with the shared buffer layout. */
static int port_vk_make_words_pipeline(VkShaderModule module, VkPipeline *pipeline)
{
	VkComputePipelineCreateInfo const info = {
		.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
		.stage = { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = module, .pName = "main" },
		.layout = port_vk_words_layout, .basePipelineIndex = -1 };
	return vkCreateComputePipelines(port_vk_device, port_vk_code, 1, &info, NULL, pipeline) == VK_SUCCESS;
}

/* Create the depth pipeline and shared descriptor set on first use. Return 1 on success.
   Cache failures too. port_vk_release_buffers frees any objects created before a failure. */
static int port_vk_words_ready(void)
{
	VkDescriptorSetLayoutBinding binding;
	VkDescriptorSetLayoutCreateInfo set_info;
	VkPushConstantRange range;
	VkPipelineLayoutCreateInfo layout_info;
	VkDescriptorPoolSize pool_size;
	VkDescriptorPoolCreateInfo pool_info;
	VkDescriptorSetAllocateInfo allocate_info;
	uint32_t *words;
	size_t count = 0;
	if (port_vk_words_state)
		return port_vk_words_state > 0;
	port_vk_words_state = -1;
	if (!port_vk_queue_computes)
		return 0;
	words = port_shader_depth_words(&count);
	if (!port_vk_shader(words, count, &port_vk_words_module))
		return 0;
	memset(&binding, 0, sizeof(binding));
	binding.binding = 0;
	binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	binding.descriptorCount = 1;
	binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
	memset(&set_info, 0, sizeof(set_info));
	set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	set_info.bindingCount = 1;
	set_info.pBindings = &binding;
	if (vkCreateDescriptorSetLayout(port_vk_device, &set_info, NULL, &port_vk_words_set_layout) != VK_SUCCESS)
		return 0;
	memset(&range, 0, sizeof(range));
	range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
	range.size = PORT_VK_WORDS_PUSH_COUNT * sizeof(uint32_t);
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layout_info.setLayoutCount = 1;
	layout_info.pSetLayouts = &port_vk_words_set_layout;
	layout_info.pushConstantRangeCount = 1;
	layout_info.pPushConstantRanges = &range;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_words_layout) != VK_SUCCESS)
		return 0;
	if (!port_vk_make_words_pipeline(port_vk_words_module, &port_vk_words_pipeline))
		return 0;
	/* the set, and a pool for it alone */
	memset(&pool_size, 0, sizeof(pool_size));
	pool_size.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	pool_size.descriptorCount = 1;
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	pool_info.maxSets = 1;
	pool_info.poolSizeCount = 1;
	pool_info.pPoolSizes = &pool_size;
	if (vkCreateDescriptorPool(port_vk_device, &pool_info, NULL, &port_vk_words_pool) != VK_SUCCESS)
		return 0;
	memset(&allocate_info, 0, sizeof(allocate_info));
	allocate_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocate_info.descriptorPool = port_vk_words_pool;
	allocate_info.descriptorSetCount = 1;
	allocate_info.pSetLayouts = &port_vk_words_set_layout;
	if (vkAllocateDescriptorSets(port_vk_device, &allocate_info, &port_vk_words_set) != VK_SUCCESS)
		return 0;
	port_vk_words_state = 1;
	return 1;
}

/* Returns 1 with a buffer bound to memory, preferring the card's own memory.
   On failure, clears both handles and returns 0. */
static int port_vk_words_buffer_make(VkDeviceSize bytes, VkBuffer *buffer, VkDeviceMemory *memory)
{
	VkFlags const usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
		VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	VkMemoryRequirements requirements;
	*buffer = VK_NULL_HANDLE;
	*memory = VK_NULL_HANDLE;
	if (!port_vk_create_buffer(bytes, usage, buffer, &requirements))
	{
		*buffer = VK_NULL_HANDLE;
		return 0;
	}
	if (port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, memory) &&
		vkBindBufferMemory(port_vk_device, *buffer, *memory, 0) == VK_SUCCESS)
		return 1;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, *buffer);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, *memory);
	return 0;
}

/* Return 1 if the shared buffer has room for BYTES. Call port_vk_words_ready first
   so it can create the descriptor set. If compute setup succeeds, the set names
   the buffer. Stencil copies can use the buffer even if setup fails.
   Return 0 if creating a larger buffer or waiting for earlier commands fails.
   The old buffer stays in place on failure. The buffer never shrinks, so stencil
   bytes copied to a separate image can always come back through it (stencil_bytes.h). */
static int port_vk_words_room(VkDeviceSize bytes)
{
	VkDescriptorBufferInfo described;
	VkWriteDescriptorSet write;
	VkBuffer buffer;
	VkDeviceMemory memory;
	if (port_vk_words_buffer && port_vk_words_size >= bytes)
		return 1;
	if (!port_vk_words_buffer_make(bytes, &buffer, &memory))
		return 0;
	/* (commands that are still out may use the smaller one, and the set) */
	if (port_vk_words_buffer && !port_vk_flush(PORT_DRAIN_BUFFER))
	{
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, buffer);
		PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, memory);
		return 0;
	}
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, port_vk_words_buffer);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_words_memory);
	port_vk_words_buffer = buffer;
	port_vk_words_memory = memory;
	port_vk_words_size = bytes;
	/* (on a card without compute shaders the buffer only takes bytes from one image to another: stencil_bytes.h) */
	if (port_vk_words_state <= 0)
		return 1;
	memset(&described, 0, sizeof(described));
	described.buffer = port_vk_words_buffer;
	described.range = bytes;
	memset(&write, 0, sizeof(write));
	write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	write.dstSet = port_vk_words_set;
	write.descriptorCount = 1;
	write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	write.pBufferInfo = &described;
	vkUpdateDescriptorSets(port_vk_device, 1, &write, 0, NULL);
	return 1;
}

/* Prepares the shared compute buffer for reuse. The next transfer waits for
   earlier transfers and compute shaders to finish accessing it. Vulkan does not
   allow a wait for compute shaders on a queue that runs none. */
static void port_vk_words_begin(void)
{
	int const computes = port_vk_words_state > 0;
	port_vk_close_pass();
	port_vk_memory_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT | (computes ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : 0u),
		VK_ACCESS_TRANSFER_WRITE_BIT | (computes ? VK_ACCESS_SHADER_WRITE_BIT : 0u), VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
}

/* Record a copy of the image's pixels into the shared buffer.
   Each region gives the byte offset where its pixels go. */
static void port_vk_words_of_image(struct port_vulkan_image *image, VkBufferImageCopy const *regions, uint32_t count)
{
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, port_vk_words_buffer,
		count, regions);
}

/* Records a dispatch of the conversion shader on the pixels copied into the shared buffer.
   numbers holds the shader's three push constants. The comments above port_shader_depth_words and
   port_shader_pixel_order (graphics_shader_fixed.c) give their order.
   The shader waits for the input copy. The caller supplies the barrier before copying the output. */
static void port_vk_words_run(VkPipeline pipeline, uint32_t const numbers[PORT_VK_WORDS_PUSH_COUNT], uint32_t groups)
{
	port_vk_memory_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
	vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
	port_vk_state_forget();
	vkCmdBindDescriptorSets(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, port_vk_words_layout, 0, 1,
		&port_vk_words_set, 0, NULL);
	vkCmdPushConstants(port_vk_commands, port_vk_words_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0,
		PORT_VK_WORDS_PUSH_COUNT * sizeof(uint32_t), numbers);
	vkCmdDispatch(port_vk_commands, groups, 1, 1);
}

/* Records a copy of the image's words from byte offset `from` in the shared buffer
   to the image's physical address in the carry buffer. */
static void port_vk_words_carry(struct port_vulkan_image const *image, VkDeviceSize from)
{
	VkBufferCopy copy;
	copy.srcOffset = from;
	copy.dstOffset = image->physical;
	copy.size = (VkDeviceSize)image->pitch * image->height;
	/* the words are written, and what earlier commands did with the carry
	   buffer is done, before they go there */
	port_vk_memory_barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBuffer(port_vk_commands, port_vk_words_buffer, port_vk_carry, 1, &copy);
	/* for the commands after (an image filled over the carried bytes), and
	   the host's read when they come to the memory */
	port_vk_memory_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_HOST_BIT,
		VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_HOST_READ_BIT);
	port_vk_carry_busy_add(image->physical, port_vk_image_end(image));
}

/* the stencils of a depth image that has them in an image of their own, to where the shader looks for them */
static void port_vk_words_of_stencils(struct port_vulkan_image *stencils, VkDeviceSize at)
{
	VkBufferImageCopy region;
	port_vk_layout(stencils, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_region(stencils, &region);
	region.bufferOffset = at;
	port_vk_words_of_image(stencils, &region, 1);
}

/* Records the conversion of a depth image to packed depth and stencil words,
   or to depths alone as floats when raw is set. Returns the output offset in
   bytes for the next copy, though the shader takes the offset in words.
   Call port_vk_depth_words_ready and port_vk_begin first. Both must succeed. */
static VkDeviceSize port_vk_depth_words(struct port_vulkan_image *held, int raw)
{
	uint32_t const pixels = held->width * held->height, groups = PORT_VK_WORDS_GROUPS(pixels);
	uint32_t const numbers[PORT_VK_WORDS_PUSH_COUNT] = {
		groups * PORT_VK_WORDS_OF_PARTS,
		(port_vk_depth_float ? PORT_WORDS_FLOAT : 0u) | (raw ? PORT_WORDS_RAW : 0u) | (held->over_w ? PORT_WORDS_OVER : 0u),
		pixels };
	VkBufferImageCopy regions[2];
	port_vk_words_begin();
	port_vk_layout(held, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_regions(held, regions);
	port_vk_words_of_image(held, regions, held->stencils_apart ? 1 : 2);
	if (held->stencils_apart)
		port_vk_words_of_stencils(held->stencils, regions[1].bufferOffset);
	port_vk_words_run(port_vk_words_pipeline, numbers, groups);
	return (VkDeviceSize)numbers[0] * sizeof(uint32_t);
}

/* whether the card can make a depth image's words: the shader, and the buffer's room.
   Growing the buffer flushes the recorded commands */
static int port_vk_depth_words_ready(struct port_vulkan_image const *held)
{
	uint32_t const groups = PORT_VK_WORDS_GROUPS(held->width * held->height);
	return groups <= PORT_VK_WORDS_GROUPS_MOST && port_vk_words_ready() &&
		port_vk_words_room(port_vk_depth_buffer_bytes(groups));
}

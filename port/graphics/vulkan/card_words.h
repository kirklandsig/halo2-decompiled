/* port/graphics/vulkan/card_words.h: words the card works out itself with a compute shader, in a buffer of its own */

/* Two shaders work here: the first makes a depth buffer's words from its image (below), the second puts
   a swizzled target's words into the other order (pixel_order.h). Both read and write one buffer of the
   card's own memory, each word of it numbered; a copy brings an image's pixels to its start, and the
   words go on from where the shader left them, into an image (target_copies.h) or to the carry buffer. A
   card whose drawing queue runs no compute shaders takes the way through the memory. */

/* the compute shader, in the SPIR-V words the public specification
   describes (as the drawing shaders above): 64 pixels a group, one
   storage buffer (binding 0) of 32-bit words holding the depths (one a
   pixel), then the stencils (a byte a pixel, four to a word), and the
   words written from push constant 0's word on; push constant 1 is 1 for
   a floating-point depth, push constant 2 the pixels' count (where the
   stencils start). A pixel i writes word out + i = (depth << 8) | stencil,
   the depth the low 24 bits of a whole-number depth, or a float's as
   port_vulkan_depth_word has it (the float is the word times 2 to the
   power -24, graphics.h's PORT_DEPTH_STEP): 0 for no more than zero (and
   not a number), the largest for 1 and above, else (m + c) >> s, with m
   the float's 24-bit mantissa, s = 126 - its exponent (no more than 24,
   else 0) and c the rounding's half, 2^(s - 1) (nothing where s is 0: a
   word's own float has no bit below its step, so it comes back whole).
   The group's last pixels past the count read and write the buffer's
   padding. */
enum
{
	PORT_DC_VOID = 1, PORT_DC_FN, PORT_DC_UINT, PORT_DC_BOOL, PORT_DC_V3, PORT_DC_PTR_IN_V3, PORT_DC_ARRAY,
	PORT_DC_BLOCK, PORT_DC_PTR_BLOCK, PORT_DC_PTR_UINT, PORT_DC_PUSH, PORT_DC_PTR_PUSH, PORT_DC_PTR_PUSH_UINT,
	PORT_DC_C0, PORT_DC_C1, PORT_DC_C2, PORT_DC_C3, PORT_DC_C8, PORT_DC_C23, PORT_DC_C24, PORT_DC_C31, PORT_DC_C126,
	PORT_DC_C127, PORT_DC_C255, PORT_DC_C7FFFFF, PORT_DC_C800000, PORT_DC_CFFFFFF, PORT_DC_C7F800000,
	PORT_DC_GID, PORT_DC_BUFFER, PORT_DC_PC, PORT_DC_MAIN, PORT_DC_ENTRY,
	PORT_DC_G, PORT_DC_I, PORT_DC_POUT, PORT_DC_OUT, PORT_DC_PFLOAT, PORT_DC_FLOAT, PORT_DC_PCOUNT, PORT_DC_COUNT,
	PORT_DC_PD, PORT_DC_BITS, PORT_DC_IQ, PORT_DC_SI, PORT_DC_PS, PORT_DC_SW, PORT_DC_ILO, PORT_DC_SH, PORT_DC_SWS,
	PORT_DC_ST, PORT_DC_DI, PORT_DC_E0, PORT_DC_E, PORT_DC_MAN, PORT_DC_M, PORT_DC_S2, PORT_DC_LE24, PORT_DC_S2C,
	PORT_DC_PW0, PORT_DC_PW, PORT_DC_SUM,
	PORT_DC_DF0, PORT_DC_DF1, PORT_DC_GE1, PORT_DC_DF2, PORT_DC_ZERO, PORT_DC_NAN, PORT_DC_BAD, PORT_DC_DF,
	PORT_DC_ISF, PORT_DC_DEPTH, PORT_DC_DSH, PORT_DC_WORD, PORT_DC_OI, PORT_DC_PO,
	/* the raw depths (a float word a pixel) for a shadow map */
	PORT_DC_FLT, PORT_DC_FB, PORT_DC_RAWB, PORT_DC_ISRAW, PORT_DC_DFLT, PORT_DC_DRAW, PORT_DC_OUTW,
	PORT_DC_BOUND
};
#define PORT_DC_CONSTANT(id, value) PORT_SPIRV_OP(4, 43), PORT_DC_UINT, (id), (value)
#define PORT_DC_BINARY(code, type, id, a, b) PORT_SPIRV_OP(5, (code)), (type), (id), (a), (b)
#define PORT_DC_SELECT(id, condition, a, b) PORT_SPIRV_OP(6, 169), PORT_DC_UINT, (id), (condition), (a), (b)
static uint32_t const port_spirv_depth_words[] = {
	0x07230203u, 0x00010000u, 0u, PORT_DC_BOUND, 0u,
	PORT_SPIRV_OP(2, 17), 1,                              /* the Shader capability */
	PORT_SPIRV_OP(3, 14), 0, 1,                           /* logical addressing, GLSL450 memory */
	PORT_SPIRV_OP(6, 15), 5, PORT_DC_MAIN, PORT_SPIRV_MAIN, 0, PORT_DC_GID,   /* entry point: compute */
	PORT_SPIRV_OP(6, 16), PORT_DC_MAIN, 17, 64, 1, 1,     /* 64 pixels a group */
	PORT_SPIRV_OP(4, 71), PORT_DC_GID, 11, 28,            /* the built-in global invocation number */
	PORT_SPIRV_OP(4, 71), PORT_DC_ARRAY, 6, 4,            /* words 4 bytes apart */
	PORT_SPIRV_OP(3, 71), PORT_DC_BLOCK, 3,               /* a buffer block */
	PORT_SPIRV_OP(5, 72), PORT_DC_BLOCK, 0, 35, 0,        /* its words from byte 0 */
	PORT_SPIRV_OP(4, 71), PORT_DC_BUFFER, 34, 0,          /* set 0 */
	PORT_SPIRV_OP(4, 71), PORT_DC_BUFFER, 33, 0,          /* binding 0 */
	PORT_SPIRV_OP(3, 71), PORT_DC_PUSH, 2,                /* the push constants: a block */
	PORT_SPIRV_OP(5, 72), PORT_DC_PUSH, 0, 35, 0,         /* of three words */
	PORT_SPIRV_OP(5, 72), PORT_DC_PUSH, 1, 35, 4,
	PORT_SPIRV_OP(5, 72), PORT_DC_PUSH, 2, 35, 8,
	PORT_SPIRV_OP(2, 19), PORT_DC_VOID,
	PORT_SPIRV_OP(3, 33), PORT_DC_FN, PORT_DC_VOID,
	PORT_SPIRV_OP(4, 21), PORT_DC_UINT, 32, 0,            /* a 32-bit whole number, unsigned */
	PORT_SPIRV_OP(2, 20), PORT_DC_BOOL,
	PORT_SPIRV_OP(3, 22), PORT_DC_FLT, 32,                /* a 32-bit float */
	PORT_SPIRV_OP(4, 23), PORT_DC_V3, PORT_DC_UINT, 3,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_IN_V3, 1, PORT_DC_V3,
	PORT_SPIRV_OP(3, 29), PORT_DC_ARRAY, PORT_DC_UINT,
	PORT_SPIRV_OP(3, 30), PORT_DC_BLOCK, PORT_DC_ARRAY,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_BLOCK, 2, PORT_DC_BLOCK,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_UINT, 2, PORT_DC_UINT,
	PORT_SPIRV_OP(5, 30), PORT_DC_PUSH, PORT_DC_UINT, PORT_DC_UINT, PORT_DC_UINT,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_PUSH, 9, PORT_DC_PUSH,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_PUSH_UINT, 9, PORT_DC_UINT,
	PORT_DC_CONSTANT(PORT_DC_C0, 0), PORT_DC_CONSTANT(PORT_DC_C1, 1), PORT_DC_CONSTANT(PORT_DC_C2, 2),
	PORT_DC_CONSTANT(PORT_DC_C3, 3), PORT_DC_CONSTANT(PORT_DC_C8, 8), PORT_DC_CONSTANT(PORT_DC_C23, 23),
	PORT_DC_CONSTANT(PORT_DC_C24, 24), PORT_DC_CONSTANT(PORT_DC_C31, 31), PORT_DC_CONSTANT(PORT_DC_C126, 126),
	PORT_DC_CONSTANT(PORT_DC_C127, 127), PORT_DC_CONSTANT(PORT_DC_C255, 255),
	PORT_DC_CONSTANT(PORT_DC_C7FFFFF, 0x7fffffu), PORT_DC_CONSTANT(PORT_DC_C800000, 0x800000u),
	PORT_DC_CONSTANT(PORT_DC_CFFFFFF, 0xffffffu), PORT_DC_CONSTANT(PORT_DC_C7F800000, 0x7f800000u),
	PORT_SPIRV_OP(4, 59), PORT_DC_PTR_IN_V3, PORT_DC_GID, 1,       /* the variables: the invocation's number, */
	PORT_SPIRV_OP(4, 59), PORT_DC_PTR_BLOCK, PORT_DC_BUFFER, 2,    /* the buffer, */
	PORT_SPIRV_OP(4, 59), PORT_DC_PTR_PUSH, PORT_DC_PC, 9,         /* the push constants */
	PORT_SPIRV_OP(5, 54), PORT_DC_VOID, PORT_DC_MAIN, 0, PORT_DC_FN,
	PORT_SPIRV_OP(2, 248), PORT_DC_ENTRY,
	PORT_SPIRV_OP(4, 61), PORT_DC_V3, PORT_DC_G, PORT_DC_GID,
	PORT_SPIRV_OP(5, 81), PORT_DC_UINT, PORT_DC_I, PORT_DC_G, 0,   /* i: the pixel */
	PORT_SPIRV_OP(5, 65), PORT_DC_PTR_PUSH_UINT, PORT_DC_POUT, PORT_DC_PC, PORT_DC_C0,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_OUT, PORT_DC_POUT,
	PORT_SPIRV_OP(5, 65), PORT_DC_PTR_PUSH_UINT, PORT_DC_PFLOAT, PORT_DC_PC, PORT_DC_C1,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_FLOAT, PORT_DC_PFLOAT,
	PORT_SPIRV_OP(5, 65), PORT_DC_PTR_PUSH_UINT, PORT_DC_PCOUNT, PORT_DC_PC, PORT_DC_C2,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_COUNT, PORT_DC_PCOUNT,
	PORT_SPIRV_OP(6, 65), PORT_DC_PTR_UINT, PORT_DC_PD, PORT_DC_BUFFER, PORT_DC_C0, PORT_DC_I,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_BITS, PORT_DC_PD,  /* the depth's 32 bits */
	/* the stencil: byte i & 3 of word count + i / 4 */
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_IQ, PORT_DC_I, PORT_DC_C2),
	PORT_DC_BINARY(128, PORT_DC_UINT, PORT_DC_SI, PORT_DC_COUNT, PORT_DC_IQ),
	PORT_SPIRV_OP(6, 65), PORT_DC_PTR_UINT, PORT_DC_PS, PORT_DC_BUFFER, PORT_DC_C0, PORT_DC_SI,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_SW, PORT_DC_PS,
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_ILO, PORT_DC_I, PORT_DC_C3),
	PORT_DC_BINARY(196, PORT_DC_UINT, PORT_DC_SH, PORT_DC_ILO, PORT_DC_C3),
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_SWS, PORT_DC_SW, PORT_DC_SH),
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_ST, PORT_DC_SWS, PORT_DC_C255),
	/* a whole-number depth: its low 24 bits */
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_DI, PORT_DC_BITS, PORT_DC_CFFFFFF),
	/* a float's: exponent e, mantissa m, s = 126 - e (24 at most, else 31
	   and the result 0), the half 2^(s - 1), (m + the half) >> s */
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_E0, PORT_DC_BITS, PORT_DC_C23),
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_E, PORT_DC_E0, PORT_DC_C255),
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_MAN, PORT_DC_BITS, PORT_DC_C7FFFFF),
	PORT_DC_BINARY(197, PORT_DC_UINT, PORT_DC_M, PORT_DC_MAN, PORT_DC_C800000),
	PORT_DC_BINARY(130, PORT_DC_UINT, PORT_DC_S2, PORT_DC_C126, PORT_DC_E),
	PORT_DC_BINARY(178, PORT_DC_BOOL, PORT_DC_LE24, PORT_DC_S2, PORT_DC_C24),
	PORT_DC_SELECT(PORT_DC_S2C, PORT_DC_LE24, PORT_DC_S2, PORT_DC_C31),
	PORT_DC_BINARY(196, PORT_DC_UINT, PORT_DC_PW0, PORT_DC_C1, PORT_DC_S2C),
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_PW, PORT_DC_PW0, PORT_DC_C1),
	PORT_DC_BINARY(128, PORT_DC_UINT, PORT_DC_SUM, PORT_DC_M, PORT_DC_PW),
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_DF0, PORT_DC_SUM, PORT_DC_S2C),
	PORT_DC_SELECT(PORT_DC_DF1, PORT_DC_LE24, PORT_DC_DF0, PORT_DC_C0),
	PORT_DC_BINARY(174, PORT_DC_BOOL, PORT_DC_GE1, PORT_DC_E, PORT_DC_C127),
	PORT_DC_SELECT(PORT_DC_DF2, PORT_DC_GE1, PORT_DC_CFFFFFF, PORT_DC_DF1),
	PORT_DC_BINARY(170, PORT_DC_BOOL, PORT_DC_ZERO, PORT_DC_BITS, PORT_DC_C0),
	PORT_DC_BINARY(172, PORT_DC_BOOL, PORT_DC_NAN, PORT_DC_BITS, PORT_DC_C7F800000),
	PORT_DC_BINARY(166, PORT_DC_BOOL, PORT_DC_BAD, PORT_DC_ZERO, PORT_DC_NAN),
	PORT_DC_SELECT(PORT_DC_DF, PORT_DC_BAD, PORT_DC_C0, PORT_DC_DF2),
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_FB, PORT_DC_FLOAT, PORT_DC_C1),
	PORT_DC_BINARY(171, PORT_DC_BOOL, PORT_DC_ISF, PORT_DC_FB, PORT_DC_C0),
	PORT_DC_SELECT(PORT_DC_DEPTH, PORT_DC_ISF, PORT_DC_DF, PORT_DC_DI),
	/* the word, to out + i */
	PORT_DC_BINARY(196, PORT_DC_UINT, PORT_DC_DSH, PORT_DC_DEPTH, PORT_DC_C8),
	PORT_DC_BINARY(197, PORT_DC_UINT, PORT_DC_WORD, PORT_DC_DSH, PORT_DC_ST),
	/* with push constant 1's value 2 set, the depth as a float's
	   bits in its place (a shadow map's raw depths) */
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_RAWB, PORT_DC_FLOAT, PORT_DC_C2),
	PORT_DC_BINARY(171, PORT_DC_BOOL, PORT_DC_ISRAW, PORT_DC_RAWB, PORT_DC_C0),
	PORT_SPIRV_OP(4, 112), PORT_DC_FLT, PORT_DC_DFLT, PORT_DC_DEPTH,
	PORT_SPIRV_OP(4, 124), PORT_DC_UINT, PORT_DC_DRAW, PORT_DC_DFLT,
	PORT_DC_SELECT(PORT_DC_OUTW, PORT_DC_ISRAW, PORT_DC_DRAW, PORT_DC_WORD),
	PORT_DC_BINARY(128, PORT_DC_UINT, PORT_DC_OI, PORT_DC_OUT, PORT_DC_I),
	PORT_SPIRV_OP(6, 65), PORT_DC_PTR_UINT, PORT_DC_PO, PORT_DC_BUFFER, PORT_DC_C0, PORT_DC_OI,
	PORT_SPIRV_OP(3, 62), PORT_DC_PO, PORT_DC_OUTW,
	PORT_SPIRV_OP(1, 253),
	PORT_SPIRV_OP(1, 56)
};

/* the groups of 64 a number of pixels takes */
#define PORT_VK_WORDS_GROUPS(pixels) (((pixels) + 63) / 64)

/* the pipeline, its layout and set, and the buffer, made the first time
   (1 ready, -1 none: the way through the memory is kept) */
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
static int port_vk_words_ready(void)
{
	VkDescriptorSetLayoutBinding binding;
	VkDescriptorSetLayoutCreateInfo set_info;
	VkPushConstantRange range;
	VkPipelineLayoutCreateInfo layout_info;
	VkComputePipelineCreateInfo pipeline_info;
	VkDescriptorPoolSize pool_size;
	VkDescriptorPoolCreateInfo pool_info;
	VkDescriptorSetAllocateInfo allocate_info;
	if (port_vk_words_state)
		return port_vk_words_state > 0;
	port_vk_words_state = -1;
	if (!port_vk_queue_computes)
		return 0;
	if (!port_vk_shader(port_spirv_depth_words, sizeof(port_spirv_depth_words), &port_vk_words_module))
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
	range.size = 3 * sizeof(uint32_t);
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layout_info.setLayoutCount = 1;
	layout_info.pSetLayouts = &port_vk_words_set_layout;
	layout_info.pushConstantRangeCount = 1;
	layout_info.pPushConstantRanges = &range;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_words_layout) != VK_SUCCESS)
		return 0;
	memset(&pipeline_info, 0, sizeof(pipeline_info));
	pipeline_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
	pipeline_info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	pipeline_info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
	pipeline_info.stage.module = port_vk_words_module;
	pipeline_info.stage.pName = "main";
	pipeline_info.layout = port_vk_words_layout;
	pipeline_info.basePipelineIndex = -1;
	if (vkCreateComputePipelines(port_vk_device, port_vk_code, 1, &pipeline_info, NULL, &port_vk_words_pipeline) !=
		VK_SUCCESS)
		return 0;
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

/* the buffer, at least bytes long (made anew, after a wait for the host
   device, when it is smaller), and the set naming it */
static int port_vk_words_room(VkDeviceSize bytes)
{
	VkBufferCreateInfo buffer_info;
	VkMemoryRequirements requirements;
	VkDescriptorBufferInfo described;
	VkWriteDescriptorSet write;
	if (port_vk_words_buffer && port_vk_words_size >= bytes)
		return 1;
	if (port_vk_words_buffer)
	{
		if (!port_vk_flush(PORT_DRAIN_BUFFER))
			return 0;
		vkDestroyBuffer(port_vk_device, port_vk_words_buffer, NULL);
		vkFreeMemory(port_vk_device, port_vk_words_memory, NULL);
		port_vk_words_buffer = VK_NULL_HANDLE;
		port_vk_words_memory = VK_NULL_HANDLE;
		port_vk_words_size = 0;
	}
	memset(&buffer_info, 0, sizeof(buffer_info));
	buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer_info.size = bytes;
	buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
		VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &buffer_info, NULL, &port_vk_words_buffer) != VK_SUCCESS)
	{
		port_vk_words_buffer = VK_NULL_HANDLE;
		return 0;
	}
	vkGetBufferMemoryRequirements(port_vk_device, port_vk_words_buffer, &requirements);
	if (!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &port_vk_words_memory) ||
		vkBindBufferMemory(port_vk_device, port_vk_words_buffer, port_vk_words_memory, 0) != VK_SUCCESS)
	{
		vkDestroyBuffer(port_vk_device, port_vk_words_buffer, NULL);
		if (port_vk_words_memory)
			vkFreeMemory(port_vk_device, port_vk_words_memory, NULL);
		port_vk_words_buffer = VK_NULL_HANDLE;
		port_vk_words_memory = VK_NULL_HANDLE;
		return 0;
	}
	port_vk_words_size = bytes;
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

/* The buffer is free to write, once what was recorded before has read and
   written it, and its words are there for a copy. */
static void port_vk_words_begin(void)
{
	port_vk_close_pass();
	port_vk_memory_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
}

/* an image's pixels to the buffer's start */
static void port_vk_words_of_image(struct port_vulkan_image *image, VkBufferImageCopy const *regions, uint32_t count)
{
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, port_vk_words_buffer,
		count, regions);
}

/* A shader over what a copy brought, 64 pixels a group, with its three
   numbers; its words are there for the copies after it. */
static void port_vk_words_run(VkPipeline pipeline, uint32_t const numbers[3], uint32_t groups)
{
	port_vk_memory_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
	vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
	port_vk_state_forget();
	vkCmdBindDescriptorSets(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, port_vk_words_layout, 0, 1,
		&port_vk_words_set, 0, NULL);
	vkCmdPushConstants(port_vk_commands, port_vk_words_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, 3 * sizeof(uint32_t),
		numbers);
	vkCmdDispatch(port_vk_commands, groups, 1, 1);
}

/* the words from a byte of the buffer on into the carry buffer, where the
   memory has the image */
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
	port_vk_carry_busy_add(image->physical, image->physical + image->pitch * image->height);
}

/* A depth image's words, as the memory holds them, or its raw depths as
   floats (raw): recorded. Returns the byte of the buffer they start at,
   behind the depths (64 words a group) and the stencils (16). */
static VkDeviceSize port_vk_depth_words(struct port_vulkan_image *held, int raw)
{
	uint32_t const pixels = held->width * held->height, groups = PORT_VK_WORDS_GROUPS(pixels);
	uint32_t const numbers[3] = { groups * 80, (port_vk_depth_float ? 1u : 0u) | (raw ? 2u : 0u), pixels };
	VkBufferImageCopy regions[2];
	port_vk_words_begin();
	port_vk_layout(held, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_regions(held, regions);
	port_vk_words_of_image(held, regions, 2);
	port_vk_words_run(port_vk_words_pipeline, numbers, groups);
	return (VkDeviceSize)numbers[0] * 4;
}

/* the shader, and the buffer's room for a depth image */
static int port_vk_depth_words_ready(struct port_vulkan_image const *held)
{
	return port_vk_words_ready() &&
		port_vk_words_room((VkDeviceSize)PORT_VK_WORDS_GROUPS(held->width * held->height) * 144 * 4);
}

/* port/graphics/vulkan/flat_shaders.h: the two shaders that draw one colour (channel_clear.h), and the buffer all corners go through */

/* ---- drawing ---- */

/* The shaders, SPIR-V words written here from the public SPIR-V
   specification (version 1.0, the Shader capability, the logical
   addressing and GLSL450 memory model every Vulkan device takes). Each
   instruction is its word count and operation code in one word, then its
   operands; the ids are numbered by hand: 1 the void type, 2 a function
   type returning it, 3 the 32-bit float, 4 a vector of four of them, 5
   and 6 pointers to such a vector as an input and an output, 7 the entry
   function, 8 its first block, 9 and 10 the inputs, 11 and 12 the
   outputs, 13 and 14 loaded values (the fragment shader adds 15 and 16,
   constants, and 17, a result). */
#define PORT_SPIRV_OP(words, code) (((uint32_t)(words) << 16) | (code))
#define PORT_SPIRV_MAIN 0x6e69616du     /* "main", then a zero word ends it */

/* the header and the declarations both shaders share, after their
   entry point and decorations */
#define PORT_SPIRV_HEADER(bound) 0x07230203u, 0x00010000u, 0u, (bound), 0u, \
	PORT_SPIRV_OP(2, 17), 1,              /* the Shader capability */ \
	PORT_SPIRV_OP(3, 14), 0, 1           /* logical addressing, GLSL450 memory */
#define PORT_SPIRV_TYPES \
	PORT_SPIRV_OP(2, 19), 1,              /* 1: void */ \
	PORT_SPIRV_OP(3, 33), 2, 1,           /* 2: a function returning 1 */ \
	PORT_SPIRV_OP(3, 22), 3, 32,          /* 3: a 32-bit float */ \
	PORT_SPIRV_OP(4, 23), 4, 3, 4,        /* 4: four of them */ \
	PORT_SPIRV_OP(4, 32), 5, 1, 4,        /* 5: an input pointer to 4 */ \
	PORT_SPIRV_OP(4, 32), 6, 3, 4         /* 6: an output pointer to 4 */

/* the vertex shader: input 0 (the place, already where the device puts the
   window: port_vk_clear_corners) to the position, input 1 (the colour) to
   output 0, unweighted by depth */
static uint32_t const port_spirv_vertex[] = {
	PORT_SPIRV_HEADER(15),
	PORT_SPIRV_OP(9, 15), 0, 7, PORT_SPIRV_MAIN, 0, 9, 10, 11, 12,   /* entry point: vertex, 7, its variables */
	PORT_SPIRV_OP(4, 71), 9, 30, 0,       /* 9 at location 0 */
	PORT_SPIRV_OP(4, 71), 10, 30, 1,      /* 10 at location 1 */
	PORT_SPIRV_OP(4, 71), 11, 11, 0,      /* 11 is the built-in position */
	PORT_SPIRV_OP(4, 71), 12, 30, 0,      /* 12 at location 0 */
	PORT_SPIRV_OP(3, 71), 12, 13,         /* 12 not weighted by depth */
	PORT_SPIRV_TYPES,
	PORT_SPIRV_OP(4, 59), 5, 9, 1,        /* the variables: 9 and 10 inputs */
	PORT_SPIRV_OP(4, 59), 5, 10, 1,
	PORT_SPIRV_OP(4, 59), 6, 11, 3,       /* 11 and 12 outputs */
	PORT_SPIRV_OP(4, 59), 6, 12, 3,
	PORT_SPIRV_OP(5, 54), 1, 7, 0, 2,     /* function 7 */
	PORT_SPIRV_OP(2, 248), 8,             /* block 8 */
	PORT_SPIRV_OP(4, 61), 4, 13, 9,       /* 13 = load 9 */
	PORT_SPIRV_OP(3, 62), 11, 13,         /* store 13 in 11 */
	PORT_SPIRV_OP(4, 61), 4, 14, 10,      /* 14 = load 10 */
	PORT_SPIRV_OP(3, 62), 12, 14,         /* store 14 in 12 */
	PORT_SPIRV_OP(1, 253),                /* return */
	PORT_SPIRV_OP(1, 56)                  /* the function ends */
};

/* the fragment shader: input 0 (the colour, unweighted by depth) less
   PORT_RASTER_NUDGE in each part (15, made a vector 16) to output 0, the
   image */
static uint32_t const port_spirv_fragment[] = {
	PORT_SPIRV_HEADER(18),
	PORT_SPIRV_OP(7, 15), 4, 7, PORT_SPIRV_MAIN, 0, 9, 10,   /* entry point: fragment, 7, its variables */
	PORT_SPIRV_OP(3, 16), 7, 7,           /* the window's origin at its upper left */
	PORT_SPIRV_OP(4, 71), 9, 30, 0,       /* 9 at location 0 */
	PORT_SPIRV_OP(3, 71), 9, 13,          /* 9 not weighted by depth */
	PORT_SPIRV_OP(4, 71), 10, 30, 0,      /* 10 at location 0 */
	PORT_SPIRV_OP(3, 71), 17, 42,         /* 17 a step of its own */
	PORT_SPIRV_TYPES,
	PORT_SPIRV_OP(4, 43), 3, 15, PORT_RASTER_NUDGE_BITS,   /* 15: the nudge, a float */
	PORT_SPIRV_OP(7, 44), 4, 16, 15, 15, 15, 15,           /* 16: four of it */
	PORT_SPIRV_OP(4, 59), 5, 9, 1,        /* 9 an input */
	PORT_SPIRV_OP(4, 59), 6, 10, 3,       /* 10 an output */
	PORT_SPIRV_OP(5, 54), 1, 7, 0, 2,     /* function 7 */
	PORT_SPIRV_OP(2, 248), 8,             /* block 8 */
	PORT_SPIRV_OP(4, 61), 4, 13, 9,       /* 13 = load 9 */
	PORT_SPIRV_OP(5, 131), 4, 17, 13, 16, /* 17 = 13 less 16 */
	PORT_SPIRV_OP(3, 62), 10, 17,         /* store 17 in 10 */
	PORT_SPIRV_OP(1, 253),
	PORT_SPIRV_OP(1, 56)
};

static int port_vk_shader(uint32_t const *words, size_t bytes, VkShaderModule *out)
{
	VkShaderModuleCreateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = bytes;
	info.pCode = words;
	{
		int made;
		/* the pipelines' time (graphics_time.c) */
		port_time_enter(PORT_TIME_PIPELINE);
		made = vkCreateShaderModule(port_vk_device, &info, NULL, out) == VK_SUCCESS;
		port_time_leave();
		return made;
	}
}

/* the shaders, the layout and the corners' buffer, the first time a draw
   needs them */
static int port_vk_drawing_ready(void)
{
	VkPipelineLayoutCreateInfo layout_info;
	VkBufferCreateInfo buffer_info;
	VkMemoryRequirements requirements;
	void *mapped = NULL;
	if (port_vk_drawing)
		return port_vk_drawing > 0;
	port_vk_drawing = -1;
	if (!port_vk_shader(port_spirv_vertex, sizeof(port_spirv_vertex), &port_vk_vertex_shader) ||
		!port_vk_shader(port_spirv_fragment, sizeof(port_spirv_fragment), &port_vk_fragment_shader))
		return port_vk_go_off("the host device did not take the port's shaders");
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_pipeline_layout) != VK_SUCCESS)
		return port_vk_go_off("no pipeline layout");
	memset(&buffer_info, 0, sizeof(buffer_info));
	buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer_info.size = (VkDeviceSize)PORT_VULKAN_VERTEX_BYTES * PORT_VULKAN_SUBMITS;   /* a part a buffer */
	/* the pixel stage's fragment shaders read a triangle's corners back
	   from it as a storage buffer */
	buffer_info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
	buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &buffer_info, NULL, &port_vk_vertex_buffer) != VK_SUCCESS)
		return port_vk_go_off("no buffer for the corners");
	vkGetBufferMemoryRequirements(port_vk_device, port_vk_vertex_buffer, &requirements);
	if ((!port_vk_allocate_written(&requirements, &port_vk_vertex_memory) &&
			!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
				&port_vk_vertex_memory)) ||
		vkBindBufferMemory(port_vk_device, port_vk_vertex_buffer, port_vk_vertex_memory, 0) != VK_SUCCESS ||
		vkMapMemory(port_vk_device, port_vk_vertex_memory, 0, (VkDeviceSize)PORT_VULKAN_VERTEX_BYTES * PORT_VULKAN_SUBMITS,
			0, &mapped) != VK_SUCCESS ||
		!mapped)
		return port_vk_go_off("no memory for the corners");
	port_vk_vertex_floats = mapped;
	port_vk_vertex_used = 0;
	port_vk_drawing = 1;
	return 1;
}

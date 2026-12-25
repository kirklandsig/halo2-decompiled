/* port/graphics/vulkan/pixel_order.h: a swizzled target's pixels put in the memory's order and back, by a compute shader */

/* A swizzled target's pixels carried: its image holds them in rows, the memory in the order in
   which a column's bits and a row's take turns (port_swizzle). The sky as water mirrors it
   (render_sky_reflection's target 21, 512 by 256) is such a target, and lies over the memory of the
   shadow map and of several small pictures, so on some levels it is parked and taken up again in
   every frame. A compute shader changes the order in the buffer the depth words use: the image's
   rows are copied there, each word goes to its place in the other order, and the result into the
   carry buffer; and the same backwards for the image when it is taken up again. A card whose
   drawing queue runs no compute shaders takes the way through the memory.

   The shader: 64 words a group, the storage buffer of port_spirv_depth_words and its three push
   constants: the word the result starts at, the word the input starts at, and the width's bits, the
   shorter side's bits (from bit 8) and the way (bit 16: 1 from the memory's order to rows). Bit b
   of a column goes to bit 2 b of the place while both sides have such a bit, and a row's to the one
   above it; the longer side's further bits follow in turn. */
#define PORT_VK_ORDER_BITS 12u           /* of a side: 4,096 at most */
static VkShaderModule port_vk_order_module;
static VkPipeline port_vk_order_pipeline;
static int port_vk_order_state;          /* 0 not made yet, 1 ready, -1 none */

struct port_vk_order_words
{
	uint32_t words[1600], id;
	size_t count;
	int kept;                            /* 0: more than there is room for */
};

static void port_vk_order_put(struct port_vk_order_words *w, unsigned code, unsigned count, uint32_t const *words)
{
	if (w->count + count + 1 > sizeof(w->words) / sizeof(w->words[0]))
	{
		w->kept = 0;
		return;
	}
	w->words[w->count++] = PORT_SPIRV_OP(count + 1, code);
	memcpy(w->words + w->count, words, count * sizeof(*words));
	w->count += count;
}
#define PORT_VK_ORDER_OP(w, code, ...) \
	do \
	{ \
		uint32_t const port_words[] = {__VA_ARGS__}; \
		port_vk_order_put(w, code, sizeof(port_words) / sizeof(port_words[0]), port_words); \
	} \
	while (0)

/* a result of two values, and of three */
static uint32_t port_vk_order_two(struct port_vk_order_words *w, unsigned code, uint32_t type, uint32_t a, uint32_t b)
{
	uint32_t const id = w->id++;
	PORT_VK_ORDER_OP(w, code, type, id, a, b);
	return id;
}

static int port_vk_order_make(struct port_vk_order_words *w)
{
	enum
	{
		VOID = 1, FN, UINT, BOOL, V3, PTR_IN_V3, ARRAY, BLOCK, PTR_BLOCK, PTR_UINT, PUSH, PTR_PUSH, PTR_PUSH_UINT, GID, BUFFER,
		PC, MAIN, ENTRY, NUMBER, FIRST = NUMBER + 32       /* the whole numbers 0 to 31 */
	};
	uint32_t g, i, pushed[3], place, wide, common, back, column, row, mask, from, to, in, out, value;
	unsigned b;
	memset(w, 0, sizeof(*w));
	w->kept = 1;
	w->id = FIRST;
	w->words[0] = 0x07230203u;
	w->words[1] = 0x00010000u;
	w->count = 5;
	PORT_VK_ORDER_OP(w, 17, 1);                            /* the Shader capability */
	PORT_VK_ORDER_OP(w, 14, 0, 1);
	PORT_VK_ORDER_OP(w, 15, 5, MAIN, PORT_SPIRV_MAIN, 0, GID);   /* entry point: compute, 64 words a group */
	PORT_VK_ORDER_OP(w, 16, MAIN, 17, 64, 1, 1);
	PORT_VK_ORDER_OP(w, 71, GID, 11, 28);
	PORT_VK_ORDER_OP(w, 71, ARRAY, 6, 4);
	PORT_VK_ORDER_OP(w, 71, BLOCK, 3);
	PORT_VK_ORDER_OP(w, 72, BLOCK, 0, 35, 0);
	PORT_VK_ORDER_OP(w, 71, BUFFER, 34, 0);
	PORT_VK_ORDER_OP(w, 71, BUFFER, 33, 0);
	PORT_VK_ORDER_OP(w, 71, PUSH, 2);
	for (b = 0; b < 3; b++)
		PORT_VK_ORDER_OP(w, 72, PUSH, b, 35, 4 * b);
	PORT_VK_ORDER_OP(w, 19, VOID);
	PORT_VK_ORDER_OP(w, 33, FN, VOID);
	PORT_VK_ORDER_OP(w, 21, UINT, 32, 0);
	PORT_VK_ORDER_OP(w, 20, BOOL);
	PORT_VK_ORDER_OP(w, 23, V3, UINT, 3);
	PORT_VK_ORDER_OP(w, 32, PTR_IN_V3, 1, V3);
	PORT_VK_ORDER_OP(w, 29, ARRAY, UINT);
	PORT_VK_ORDER_OP(w, 30, BLOCK, ARRAY);
	PORT_VK_ORDER_OP(w, 32, PTR_BLOCK, 2, BLOCK);
	PORT_VK_ORDER_OP(w, 32, PTR_UINT, 2, UINT);
	PORT_VK_ORDER_OP(w, 30, PUSH, UINT, UINT, UINT);
	PORT_VK_ORDER_OP(w, 32, PTR_PUSH, 9, PUSH);
	PORT_VK_ORDER_OP(w, 32, PTR_PUSH_UINT, 9, UINT);
	for (b = 0; b < 32; b++)
		PORT_VK_ORDER_OP(w, 43, UINT, NUMBER + b, b);
	PORT_VK_ORDER_OP(w, 59, PTR_IN_V3, GID, 1);
	PORT_VK_ORDER_OP(w, 59, PTR_BLOCK, BUFFER, 2);
	PORT_VK_ORDER_OP(w, 59, PTR_PUSH, PC, 9);
	PORT_VK_ORDER_OP(w, 54, VOID, MAIN, 0, FN);
	PORT_VK_ORDER_OP(w, 248, ENTRY);
	g = w->id++;
	PORT_VK_ORDER_OP(w, 61, V3, g, GID);
	i = w->id++;
	PORT_VK_ORDER_OP(w, 81, UINT, i, g, 0);
	for (b = 0; b < 3; b++)
	{
		uint32_t const at = port_vk_order_two(w, 65, PTR_PUSH_UINT, PC, NUMBER + b);
		pushed[b] = w->id++;
		PORT_VK_ORDER_OP(w, 61, UINT, pushed[b], at);
	}
	wide = port_vk_order_two(w, 199, UINT, pushed[2], NUMBER + 31);
	common = port_vk_order_two(w, 199, UINT, port_vk_order_two(w, 194, UINT, pushed[2], NUMBER + 8), NUMBER + 31);
	back = port_vk_order_two(w, 171, BOOL, port_vk_order_two(w, 194, UINT, pushed[2], NUMBER + 16), NUMBER);
	mask = port_vk_order_two(w, 130, UINT, port_vk_order_two(w, 196, UINT, NUMBER + 1, wide), NUMBER + 1);
	column = port_vk_order_two(w, 199, UINT, i, mask);
	row = port_vk_order_two(w, 194, UINT, i, wide);
	place = NUMBER;
	for (b = 0; b < PORT_VK_ORDER_BITS; b++)
	{
		uint32_t const both = port_vk_order_two(w, 176, BOOL, NUMBER + b, common);
		uint32_t const past = port_vk_order_two(w, 128, UINT, common, NUMBER + b);
		uint32_t const columns = w->id++, rows = w->id++;
		PORT_VK_ORDER_OP(w, 169, UINT, columns, both, NUMBER + 2 * b, past);
		PORT_VK_ORDER_OP(w, 169, UINT, rows, both, NUMBER + 2 * b + 1, past);
		from = port_vk_order_two(w, 199, UINT, port_vk_order_two(w, 194, UINT, column, NUMBER + b), NUMBER + 1);
		place = port_vk_order_two(w, 197, UINT, place, port_vk_order_two(w, 196, UINT, from, columns));
		from = port_vk_order_two(w, 199, UINT, port_vk_order_two(w, 194, UINT, row, NUMBER + b), NUMBER + 1);
		place = port_vk_order_two(w, 197, UINT, place, port_vk_order_two(w, 196, UINT, from, rows));
	}
	from = w->id++;
	PORT_VK_ORDER_OP(w, 169, UINT, from, back, place, i);
	to = w->id++;
	PORT_VK_ORDER_OP(w, 169, UINT, to, back, i, place);
	in = w->id++;
	from = port_vk_order_two(w, 128, UINT, pushed[1], from);
	PORT_VK_ORDER_OP(w, 65, PTR_UINT, in, BUFFER, NUMBER, from);
	value = w->id++;
	PORT_VK_ORDER_OP(w, 61, UINT, value, in);
	out = w->id++;
	to = port_vk_order_two(w, 128, UINT, pushed[0], to);
	PORT_VK_ORDER_OP(w, 65, PTR_UINT, out, BUFFER, NUMBER, to);
	PORT_VK_ORDER_OP(w, 62, out, value);
	port_vk_order_put(w, 253, 0, NULL);
	port_vk_order_put(w, 56, 0, NULL);
	w->words[3] = w->id;
	return w->kept;
}

static int port_vk_swizzled_carriable(struct port_vulkan_image const *image)
{
	DWORD const pixels = image->width * image->height;
	return image->swizzled && !image->depth && !image->shadow && image->pitch == image->width * 4 &&
		!(image->width & (image->width - 1)) && !(image->height & (image->height - 1)) &&
		image->width <= 1u << PORT_VK_ORDER_BITS && image->height <= 1u << PORT_VK_ORDER_BITS && !(pixels % 64) &&
		image->physical < PORT_VULKAN_CARRY_BYTES &&
		(uint64_t)image->pitch * image->height <= PORT_VULKAN_CARRY_BYTES - image->physical;
}

/* the shader's pipeline, made the first time, and room for an image's words
   twice */
static int port_vk_order_ready(struct port_vulkan_image const *image)
{
	if (!port_vk_order_state)
	{
		struct port_vk_order_words *w = malloc(sizeof(*w));
		VkComputePipelineCreateInfo info;
		port_vk_order_state = -1;
		memset(&info, 0, sizeof(info));
		info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
		info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
		info.stage.pName = "main";
		info.basePipelineIndex = -1;
		if (w && port_vk_words_ready() && port_vk_order_make(w) &&
			port_vk_shader(w->words, w->count * sizeof(w->words[0]), &port_vk_order_module))
		{
			info.stage.module = port_vk_order_module;
			info.layout = port_vk_words_layout;
			if (vkCreateComputePipelines(port_vk_device, port_vk_code, 1, &info, NULL, &port_vk_order_pipeline) == VK_SUCCESS)
				port_vk_order_state = 1;
		}
		free(w);
	}
	return port_vk_order_state > 0 && port_vk_words_room((VkDeviceSize)image->width * image->height * 8);
}

/* the words at the buffer's start into the other order, behind them */
static void port_vk_order_run(struct port_vulkan_image const *image, int back)
{
	uint32_t const pixels = image->width * image->height;
	uint32_t const wide = (uint32_t)__builtin_ctz(image->width), high = (uint32_t)__builtin_ctz(image->height);
	uint32_t const numbers[3] = { pixels, 0, wide | (wide < high ? wide : high) << 8 | (back ? 0x10000u : 0) };
	port_vk_words_run(port_vk_order_pipeline, numbers, pixels / 64);
}

/* a swizzled target's image into the carry buffer, recorded: no wait */
static int port_vk_swizzled_carry(struct port_vulkan_image *image)
{
	VkBufferImageCopy region;
	if (!port_vk_swizzled_carriable(image) || !port_vk_carry_ready() || !port_vk_order_ready(image) || !port_vk_begin() ||
		!port_vk_ranges_add(&port_vk_carried, image->physical, image->physical + image->pitch * image->height))
		return 0;
	port_vk_words_begin();
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_region(image, &region);
	port_vk_words_of_image(image, &region, 1);
	port_vk_order_run(image, 0);
	port_vk_words_carry(image, (VkDeviceSize)image->pitch * image->height);
	port_vk_carry_count[PORT_CARRY_PARKED]++;
	return 1;
}

/* a swizzled target's image filled over carried bytes (port_vk_upload; what
   is not carried goes from the memory into the buffer first) */
static int port_vk_swizzled_fill(struct port_vulkan_image *image)
{
	DWORD const start = image->physical, end = start + image->pitch * image->height;
	VkDeviceSize const bytes = (VkDeviceSize)image->pitch * image->height;
	VkBufferImageCopy region;
	VkBufferCopy copy;
	if (!port_vk_carry_gaps(start, end) || !port_vk_begin())
		return 0;
	port_vk_words_begin();
	copy.srcOffset = start;
	copy.dstOffset = 0;
	copy.size = bytes;
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBuffer(port_vk_commands, port_vk_carry, port_vk_words_buffer, 1, &copy);
	port_vk_order_run(image, 1);
	port_vk_memory_barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT);
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_vk_copy_region(image, &region);
	region.bufferOffset = bytes;
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBufferToImage(port_vk_commands, port_vk_words_buffer, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		&region);
	port_vk_carry_busy_add(start, end);
	image->memory_newer = 0;
	port_target_counts.uploads++;
	port_vk_carry_count[PORT_CARRY_FILLED]++;
	return 1;
}

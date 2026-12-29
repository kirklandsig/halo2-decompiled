/* port/graphics/vulkan/pixel_order.h: a swizzled target's pixels put in the memory's order and back, by a compute shader.
   Part of graphics_vulkan.c.

   Such a target's image holds its pixels in rows. The memory has them in the order in which a column's bits and a row's
   take turns (port_swizzle), and so has the carry buffer, which keeps a parked image's pixels while another target is
   over its memory (carried_ranges.h). On some levels an image is parked and taken up again in every
   frame: the sky as water mirrors it (render_sky_reflection's target 21, 512 by 256) lies over the shadow map's memory.
   So the card changes the order itself, in the buffer that the depth words use (card_words.h): the image's rows are
   copied there, the shader puts each word in its place in the other order, and the result goes to the carry buffer. An
   image taken up again is filled the same way backwards. A card whose drawing queue runs no compute shaders takes the way
   through the memory. */

static VkShaderModule port_vk_order_module;
static VkPipeline port_vk_order_pipeline;
static int port_vk_order_state;          /* 0 not made yet, 1 ready, -1 none */

/* whether an image can go this way: sides that are powers of two and that the
   shader takes, whole groups of it, and a place within the carry buffer */
static int port_vk_swizzled_carriable(struct port_vulkan_image const *image)
{
	DWORD const pixels = image->width * image->height;
	return image->swizzled && !image->depth && port_vk_carry_fits(image) &&
		!(image->width & (image->width - 1)) && !(image->height & (image->height - 1)) &&
		image->width <= 1u << PORT_SHADER_SIDE_BITS && image->height <= 1u << PORT_SHADER_SIDE_BITS &&
		!(pixels % PORT_SHADER_WORDS_GROUP) && pixels / PORT_SHADER_WORDS_GROUP <= PORT_VK_WORDS_GROUPS_MOST;
}

/* the shader's pipeline, made the first time, and room in the buffer for the
   image's words in both orders */
static int port_vk_order_ready(struct port_vulkan_image const *image)
{
	if (!port_vk_order_state)
	{
		uint32_t *words;
		size_t count = 0;
		port_vk_order_state = -1;
		if (!port_vk_words_ready())
			return 0;
		words = port_shader_pixel_order(&count);
		if (port_vk_shader(words, count, &port_vk_order_module) &&
			port_vk_make_words_pipeline(port_vk_order_module, &port_vk_order_pipeline))
			port_vk_order_state = 1;
	}
	return port_vk_order_state > 0 && port_vk_words_room((VkDeviceSize)image->width * image->height * 2 * sizeof(uint32_t));
}

/* Records a dispatch that puts the reordered pixels just after the input. Set to_rows to undo the swizzle. */
static void port_vk_order_run(struct port_vulkan_image const *image, int to_rows)
{
	enum { PORT_VK_ORDER_SHARED_SHIFT = 8, PORT_VK_ORDER_TO_ROWS = 1u << 16 };
	uint32_t const pixels = image->width * image->height;
	uint32_t const wide = (uint32_t)__builtin_ctz(image->width), high = (uint32_t)__builtin_ctz(image->height);
	uint32_t const shared = wide < high ? wide : high;
	/* port_shader_pixel_order takes output and input offsets in words. The third word packs
	   the column bit count, the number of bits shared by both sides and the direction. */
	uint32_t const numbers[PORT_VK_WORDS_PUSH_COUNT] = {
		pixels, 0, wide | (shared << PORT_VK_ORDER_SHARED_SHIFT) | (to_rows ? PORT_VK_ORDER_TO_ROWS : 0) };
	port_vk_words_run(port_vk_order_pipeline, numbers, pixels / PORT_SHADER_WORDS_GROUP);
}

/* Records a copy of a swizzled target's image into the carry buffer.
   Growing the shared buffer can wait for earlier commands. This call does
   not wait for the new copy to finish. Returns 1 if the copy is recorded
   or 0 if the caller must copy through game memory. */
static int port_vk_swizzled_carry(struct port_vulkan_image *image)
{
	VkBufferImageCopy region;
	if (!port_vk_swizzled_carriable(image) || !port_vk_carry_ready() || !port_vk_order_ready(image) || !port_vk_begin() ||
		!port_vk_ranges_add(&port_vk_carried, image->physical, port_vk_image_end(image)))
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

/* Records commands to fill a swizzled target's image from the carry buffer.
   The caller checks that the image qualifies, the carry buffer is ready
   and port_vk_order_ready succeeds. Missing bytes come from game memory
   into the carry buffer first. Returns 1 when the commands are recorded
   or 0 if the fill cannot be recorded. */
static int port_vk_swizzled_fill(struct port_vulkan_image *image)
{
	DWORD const start = image->physical, end = port_vk_image_end(image);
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
	port_vk_memory_barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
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

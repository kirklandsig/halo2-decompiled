/* port/graphics/vulkan/channel_clear.h: a clear of some channels of a color
   target, drawn as a rectangle. A card's clear writes all four channels
   (clears.h has those); a pipeline's write mask names the ones to write, so
   the target's pixels need not go through the memory.
   Part of graphics_vulkan.c. */

static unsigned long port_vk_clear_some_count;   /* those done, for the notes */

/* a rectangle's room in the corners' buffer: two triangles */
#define PORT_VK_CLEAR_CORNER_BYTES (6 * PORT_VULKAN_CORNER_FLOATS * sizeof(float))

/* Writes the clear's rectangle into the corners' buffer as two triangles and
   takes their room there (port_vk_vertex_used). The caller has checked that
   PORT_VK_CLEAR_CORNER_BYTES are free. Each corner gets its place divided by
   the viewport's half size, which the card multiplies back exactly, and the
   clear's color. Returns the byte of the buffer the corners start at. */
static VkDeviceSize port_vk_clear_corners(DWORD x, DWORD y, DWORD width, DWORD height, D3DCOLOR color)
{
	static unsigned char const right[6] = { 0, 1, 1, 0, 1, 0 }, below[6] = { 0, 0, 1, 0, 1, 1 };
	float const scale = 1.0f / (float)PORT_HOST_VIEWPORT_HALF;
	size_t const at = port_vk_corners_at(PORT_VK_PART) + port_vk_vertex_used;
	float *corner = port_vk_vertex_floats + at / sizeof(float);
	int i;
	for (i = 0; i < 6; i++, corner += PORT_VULKAN_CORNER_FLOATS)
	{
		corner[0] = (float)(x + right[i] * width) * scale;
		corner[1] = (float)(y + below[i] * height) * scale;
		corner[2] = 0.5f;
		corner[3] = 1.0f;
		port_vk_word_color(color, corner + 4);
	}
	port_vk_vertex_used += PORT_VK_CLEAR_CORNER_BYTES;
	return at;
}

/* Maps each selected byte of the game's ARGB mask to Vulkan's R, G, B and A write bits. */
PORT_VK_INLINE VkFlags port_vk_color_writes(DWORD mask)
{
	return ((mask & 0x00ff0000u) ? 1u : 0) | ((mask & 0x0000ff00u) ? 2u : 0) |
		((mask & 0x000000ffu) ? 4u : 0) | ((mask & 0xff000000u) ? 8u : 0);
}

/* Records a draw to clear the color channels selected by mask with a rectangle that covers the same pixels
   as the software clear. Visibility tests ignore this draw. Returns 0 for a software clear, 1 if the backend
   handles the clear, or 2 if the caller must also clear memory for the check. */
int port_vulkan_clear_some(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color)
{
	VkPipeline pipeline;
	struct port_vulkan_image *image;
	int done = 0;
	if (!width || !height)
		return port_vulkan_on();
	pthread_mutex_lock(&port_vulkan_lock);
	port_time_enter(PORT_TIME_RECORD);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 1) : NULL;
	/* the shaders and the pipeline, the memory's newer pixels, and room for the corners */
	pipeline = image && port_vk_drawing_ready() ? port_vk_pipeline(port_vk_color_writes(mask)) : VK_NULL_HANDLE;
	if (pipeline && port_vk_bring_memory(image) && port_vk_begin() &&
		(port_vk_vertex_limit() - port_vk_vertex_used >= PORT_VK_CLEAR_CORNER_BYTES ||
			(port_vk_ring_turn() && port_vk_begin())))
	{
		float const half = (float)PORT_HOST_VIEWPORT_HALF;
		/* centered on the window's corner: the scale is the half size, the
		   offset 0 */
		VkViewport const view = { -half, -half, 2.0f * half, 2.0f * half, 0.0f, 1.0f };
		VkRect2D scissor;
		VkDeviceSize const offset = port_vk_clear_corners(x, y, width, height, color);
		scissor.offset.x = (int32_t)x;
		scissor.offset.y = (int32_t)y;
		scissor.extent.width = width;
		scissor.extent.height = height;
		port_vk_layout(image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
		port_vk_pass_on(image, NULL);
		/* Record any pending draw before the clear changes its pipeline and viewport. */
		port_vk_held_give();
		vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
		port_vk_state_forget();
		vkCmdSetViewport(port_vk_commands, 0, 1, &view);
		vkCmdSetScissor(port_vk_commands, 0, 1, &scissor);
		vkCmdBindVertexBuffers(port_vk_commands, 0, 1, &port_vk_vertex_buffer, &offset);
		vkCmdDraw(port_vk_commands, 6, 1, 0, 0);
		port_vk_clear_some_count++;
		if (image->shadow)
			port_vk_shadow_clear(image, x, y, width, height, mask, color);
		else
			image->image_newer = 1;
		done = image->shadow ? 2 : 1;
	}
	port_time_leave();
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

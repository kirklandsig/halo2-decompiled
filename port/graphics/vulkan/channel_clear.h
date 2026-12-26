/* port/graphics/vulkan/channel_clear.h: a clear of some channels of a colour
   target, drawn as a rectangle. A card's clear writes all four channels
   (clears.h has those); a pipeline's write mask names the ones to write, so
   the target's pixels need not go through the memory. */

static unsigned long port_vk_clear_some_count;   /* those done, for the notes */

/* a rectangle's room in the corners' buffer: two triangles */
#define PORT_VK_CLEAR_CORNER_BYTES (6 * PORT_VULKAN_CORNER_FLOATS * sizeof(float))

/* the clear's rectangle in the corners' buffer. Each corner has its place over
   the viewport's half size, which the card multiplies back exactly, and the
   clear's colour. Returns the buffer's byte they start at */
static VkDeviceSize port_vk_clear_corners(DWORD x, DWORD y, DWORD width, DWORD height, D3DCOLOR color)
{
	static unsigned char const right[6] = { 0, 1, 1, 0, 1, 0 }, below[6] = { 0, 0, 1, 0, 1, 1 };
	float const scale = 1.0f / (float)PORT_HOST_VIEWPORT_HALF;
	size_t const at = PORT_VK_PART * PORT_VULKAN_VERTEX_BYTES + port_vk_vertex_used;
	float *corner = port_vk_vertex_floats + at / sizeof(float);
	int i;
	for (i = 0; i < 6; i++, corner += PORT_VULKAN_CORNER_FLOATS)
	{
		corner[0] = (float)(x + right[i] * width) * scale;
		corner[1] = (float)(y + below[i] * height) * scale;
		corner[2] = 0.5f;
		corner[3] = 1.0f;
		/* each byte over 255 comes back as that byte */
		corner[4] = (float)((color >> 16) & 0xff) / 255.0f;
		corner[5] = (float)((color >> 8) & 0xff) / 255.0f;
		corner[6] = (float)(color & 0xff) / 255.0f;
		corner[7] = (float)(color >> 24) / 255.0f;
	}
	port_vk_vertex_used += PORT_VK_CLEAR_CORNER_BYTES;
	return at;
}

/* Clear selected colour channels. Convert the selected bytes of mask into
   Vulkan write bits 1, 2, 4 and 8 for red, green, blue and alpha respectively.
   Integer corners and a matching scissor give the software clear's coverage.
   Visibility tests ignore this draw. Return 0 if the caller must clear in
   software, 1 if done, or 2 if the caller must also clear memory for the check. */
int port_vulkan_clear_some(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color)
{
	VkFlags const write = ((mask & 0x00ff0000u) ? 1u : 0) | ((mask & 0x0000ff00u) ? 2u : 0) |
		((mask & 0x000000ffu) ? 4u : 0) | ((mask & 0xff000000u) ? 8u : 0);
	struct port_vulkan_image *image;
	int done = 0;
	if (!width || !height)
		return port_vulkan_on();
	pthread_mutex_lock(&port_vulkan_lock);
	port_time_enter(PORT_TIME_RECORD);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 1) : NULL;
	/* the shaders and the pipeline, the memory's newer pixels, and room for the corners */
	if (image && port_vk_drawing_ready() && port_vk_pipeline(write) && port_vk_bring_memory(image) && port_vk_begin() &&
		(port_vk_vertex_limit() - port_vk_vertex_used >= PORT_VK_CLEAR_CORNER_BYTES ||
			(port_vk_ring_turn() && port_vk_begin())))
	{
		float const half = (float)PORT_HOST_VIEWPORT_HALF;
		/* centred on the window's corner: the scale is the half size, the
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
		vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, port_vk_pipeline(write));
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

/* port/graphics/vulkan/clears.h: clears of a target's colours, depths and stencils

   A pass for a clear alone would load and store the whole target once more, which costs a phone most
   (state.h). So a clear on an image of the open pass is a command in that pass, and any other waits: the
   next pass on the image starts with it (port_vk_pass_on). Whatever else is done with the image needs it
   in another layout, and port_vk_layout gives the clear first. A clear of some channels alone is drawn
   (channel_clear.h). */

/* the check: the caller does the same clear in the memory, so the copy of the
   memory gets it too, and the two stay in step. mask: the bits of a word it
   writes */
static void port_vk_shadow_clear(struct port_vulkan_image *image, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD mask, DWORD word)
{
	DWORD row, column;
	for (row = y; row < y + height; row++)
	{
		DWORD *words = (DWORD *)(image->shadow + (size_t)row * image->pitch) + x;
		for (column = 0; column < width; column++)
			words[column] = (words[column] & ~mask) | (word & mask);
	}
}

/* a target's image for a clear, its pixels up to date and the commands begun;
   NULL where it cannot be cleared here. WHOLE: the clear writes every part of a
   pixel. One that also covers all of an image not filled yet leaves nothing of
   what the memory or the carry buffer holds for it, so the image is not filled */
static struct port_vulkan_image *port_vk_clear_image(struct port_target const *target, DWORD x, DWORD y, DWORD width,
	DWORD height, int whole)
{
	struct port_vulkan_image *image = port_vk_image_of(target, 1);
	if (image && image->memory_newer && !image->shadow && whole && x == 0 && y == 0 && width == image->width &&
		height == image->height)
	{
		image->memory_newer = 0;
		port_vk_carry_count[PORT_CARRY_CLEARED]++;
	}
	return image && port_vk_bring_memory(image) && port_vk_begin() ? image : NULL;
}

/* whether a clear leaves nothing of the one that waits for the image */
static int port_vk_clear_covers(struct port_vulkan_image const *image, VkClearAttachment const *clear,
	VkRect2D const *rect)
{
	VkRect2D const *const under = &image->cleared.rect;
	return !(image->clear.aspectMask & ~clear->aspectMask) && under->offset.x >= rect->offset.x &&
		under->offset.y >= rect->offset.y &&
		(uint32_t)under->offset.x + under->extent.width <= (uint32_t)rect->offset.x + rect->extent.width &&
		(uint32_t)under->offset.y + under->extent.height <= (uint32_t)rect->offset.y + rect->extent.height;
}

/* a rectangle of an image cleared: in the open pass, or by the next one on it */
static void port_vk_clear_rectangle(struct port_vulkan_image *image, VkClearAttachment const *clear, DWORD x, DWORD y,
	DWORD width, DWORD height)
{
	/* the open pass has the size of its colour image, or of its depth buffer where it has no colour */
	struct port_vulkan_image const *const size = port_vk_open_colour ? port_vk_open_colour : port_vk_open_depth;
	VkClearRect cleared;
	int open;
	memset(&cleared, 0, sizeof(cleared));
	cleared.rect.offset.x = (int32_t)x;
	cleared.rect.offset.y = (int32_t)y;
	cleared.rect.extent.width = width;
	cleared.rect.extent.height = height;
	cleared.layerCount = 1;
	port_vk_layout(image, image->depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL :
		VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	if (!image->shadow)
		image->image_newer = 1;
	open = image == port_vk_open_colour || image == port_vk_open_depth;
	/* (a depth buffer may be larger than the pass it is open in) */
	if (open && !port_vk_rect_within(&cleared.rect, size->width, size->height))
	{
		port_vk_close_pass();
		open = 0;
	}
	/* one clear can wait. Another that leaves something of it has the pass begun, with the first */
	if (!open && image->clear_waits && !port_vk_clear_covers(image, clear, &cleared.rect))
	{
		port_vk_pass_alone(image);
		open = 1;
	}
	if (open)
	{
		port_vk_held_give();
		vkCmdClearAttachments(port_vk_commands, 1, clear, 1, &cleared);
		return;
	}
	image->clear = *clear;
	image->cleared = cleared;
	image->clear_waits = 1;
}

/* ---- what the target layer asks for (graphics_vulkan.h) ---- */

int port_vulkan_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, D3DCOLOR color)
{
	struct port_vulkan_image *image;
	int done = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_clear_image(target, x, y, width, height, 1) : NULL;
	if (image)
	{
		if (width && height)
		{
			/* the colour word's bytes as the image's channels: each byte
			   over 255 comes back as that byte */
			VkClearAttachment attachment;
			memset(&attachment, 0, sizeof(attachment));
			attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			attachment.clearValue.color.float32[0] = (float)((color >> 16) & 0xff) / 255.0f;
			attachment.clearValue.color.float32[1] = (float)((color >> 8) & 0xff) / 255.0f;
			attachment.clearValue.color.float32[2] = (float)(color & 0xff) / 255.0f;
			attachment.clearValue.color.float32[3] = (float)(color >> 24) / 255.0f;
			port_vk_clear_rectangle(image, &attachment, x, y, width, height);
			if (image->shadow)
				port_vk_shadow_clear(image, x, y, width, height, 0xffffffffu, color);
		}
		done = image->shadow ? 2 : 1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

int port_vulkan_clear_depth(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD aspects, DWORD word)
{
	struct port_vulkan_image *image;
	int done = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 && port_vk_depth_format && target->depth ?
		port_vk_clear_image(target, x, y, width, height, (aspects & 3) == 3) : NULL;
	if (image)
	{
		if (width && height && (aspects & 3))
		{
			/* the word's 24-bit depth as the fraction the depth buffer
			   holds for it (port_vulkan_depth_fraction: the shaders' own
			   for the word), and its stencil byte; each part alone keeps
			   the other */
			VkClearAttachment attachment;
			memset(&attachment, 0, sizeof(attachment));
			attachment.aspectMask = ((aspects & 1) ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
				((aspects & 2) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
			attachment.clearValue.depthStencil.depth = port_vk_depth_held(image, word >> 8);
			attachment.clearValue.depthStencil.stencil = word & 0xffu;
			port_vk_clear_rectangle(image, &attachment, x, y, width, height);
			image->clear_depth = word >> 8;
			if (image->shadow)
				port_vk_shadow_clear(image, x, y, width, height,
					((aspects & 1) ? 0xffffff00u : 0) | ((aspects & 2) ? 0xffu : 0), word);
		}
		done = image->shadow ? 2 : 1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

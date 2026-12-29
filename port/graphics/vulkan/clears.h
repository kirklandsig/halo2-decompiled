/* port/graphics/vulkan/clears.h: the Vulkan backend's clears of a target's color, depth or stencil.
   Part of graphics_vulkan.c.

   A separate pass can cost a phone another load and store of the whole target (state.h).
   Record the clear in the open pass when it fits. Otherwise save it for the start of the
   next pass on the image (port_vk_pass_on). A change of layout applies any pending clear
   first (port_vk_layout). Clears of selected colour channels use a draw (channel_clear.h). */

/* Converts the game's ARGB word to RGBA for clears and draw constants.
   Each byte divided by 255 comes back as that byte when the card writes the image. */
PORT_VK_INLINE void port_vk_word_color(DWORD word, float out[4])
{
	out[0] = (float)((word >> 16) & 0xff) / 255.0f;
	out[1] = (float)((word >> 8) & 0xff) / 255.0f;
	out[2] = (float)(word & 0xff) / 255.0f;
	out[3] = (float)(word >> 24) / 255.0f;
}

/* Applies the caller's video memory clear to the shadow copy during the check
   so port_vk_upload_changes sees only the game's writes. The mask selects
   the bits to take from word. */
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

/* Does this rectangle cover the entire image? */
PORT_VK_INLINE int port_vk_whole_image(struct port_vulkan_image const *image, DWORD x, DWORD y, DWORD width, DWORD height)
{
	return x == 0 && y == 0 && width == image->width && height == image->height;
}

/* Prepares the target's image for a clear and starts recording commands if needed. Returns NULL on failure.
   When whole is set, the clear writes every part of each pixel. If it covers the entire image,
   the upload from memory or the carry buffer can be skipped unless the check needs a shadow copy. */
static struct port_vulkan_image *port_vk_clear_image(struct port_target const *target, DWORD x, DWORD y, DWORD width,
	DWORD height, int whole)
{
	struct port_vulkan_image *image = port_vk_image_of(target, 1);
	if (image && image->memory_newer && !image->shadow && whole && port_vk_whole_image(image, x, y, width, height))
	{
		image->memory_newer = 0;
		port_vk_carry_count[PORT_CARRY_CLEARED]++;
	}
	return image && port_vk_bring_memory(image) && port_vk_begin() ? image : NULL;
}

/* Does the new clear cover the pending clear's entire rectangle and all its aspects? */
static int port_vk_clear_covers(struct port_vulkan_image const *image, VkClearAttachment const *clear,
	VkRect2D const *rect)
{
	VkRect2D const *const under = &image->cleared.rect;
	return !(image->clear.aspectMask & ~clear->aspectMask) && under->offset.x >= rect->offset.x &&
		under->offset.y >= rect->offset.y &&
		(uint32_t)under->offset.x + under->extent.width <= (uint32_t)rect->offset.x + rect->extent.width &&
		(uint32_t)under->offset.y + under->extent.height <= (uint32_t)rect->offset.y + rect->extent.height;
}

/* Prepares the depth image for a stencil clear. A partial clear needs the old stencil
   values outside the rectangle, so restore them from the separate image if necessary.
   A full clear can discard them. Returns 1 if the clear can proceed and 0 if restoration fails. */
static int port_vk_clear_stencils(struct port_vulkan_image *image, DWORD x, DWORD y, DWORD width, DWORD height)
{
	if (port_vk_whole_image(image, x, y, width, height))
		image->stencils_apart = 0;
	return port_vk_stencils_join(image);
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
	/* Only one clear can wait. If the new clear cannot replace it, start a pass with the pending clear. */
	if (!open && image->clear_waits && !port_vk_clear_covers(image, clear, &cleared.rect))
	{
		port_vk_pass_alone(image);
		open = 1;
	}
	if (open)
	{
		port_vk_held_give();
		vkCmdClearAttachments(port_vk_commands, 1, clear, 1, &cleared);
		port_vk_open_cleared |= clear->aspectMask;
		return;
	}
	image->clear = *clear;
	image->cleared = cleared;
	image->clear_waits = 1;
}

/* Clears a rectangle of a color target to color, in all four channels.
   Returns 0 if the caller must clear in software, 1 if the backend
   handles the clear, or 2 if the caller must also clear memory for the check. */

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
			VkClearAttachment attachment;
			memset(&attachment, 0, sizeof(attachment));
			attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			port_vk_word_color(color, attachment.clearValue.color.float32);
			port_vk_clear_rectangle(image, &attachment, x, y, width, height);
			if (image->shadow)
				port_vk_shadow_clear(image, x, y, width, height, 0xffffffffu, color);
		}
		done = image->shadow ? 2 : 1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

/* The game's aspect bits differ from Vulkan's image aspect bits. */
enum { PORT_VK_CLEAR_DEPTH = 1, PORT_VK_CLEAR_STENCIL = 2 };

/* Clears the depth, the stencil or both in a rectangle of a depth target. aspects has the
   PORT_VK_CLEAR_ bits of the parts to clear. The other part is kept. word holds the depth in
   its upper 24 bits and the stencil in its low byte. Returns 0, 1 or 2 as port_vulkan_clear does. */
int port_vulkan_clear_depth(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD aspects, DWORD word)
{
	int const depth = aspects & PORT_VK_CLEAR_DEPTH, stencil = aspects & PORT_VK_CLEAR_STENCIL;
	struct port_vulkan_image *image;
	int done = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 && port_vk_depth_format && target->depth ?
		port_vk_clear_image(target, x, y, width, height, depth && stencil) : NULL;
	if (image && (!stencil || port_vk_clear_stencils(image, x, y, width, height)))
	{
		if (width && height && (depth || stencil))
		{
			/* Convert the upper 24 bits of word to the image's depth format
			   (a fraction or reciprocal). The low byte holds the stencil. */
			VkClearAttachment attachment;
			memset(&attachment, 0, sizeof(attachment));
			attachment.aspectMask = (depth ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
				(stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
			attachment.clearValue.depthStencil.depth = port_vk_depth_held(image, word >> 8);
			attachment.clearValue.depthStencil.stencil = word & 0xffu;
			port_vk_clear_rectangle(image, &attachment, x, y, width, height);
			image->clear_depth = word >> 8;
			if (image->shadow)
				port_vk_shadow_clear(image, x, y, width, height,
					(depth ? 0xffffff00u : 0) | (stencil ? 0xffu : 0), word);
		}
		done = image->shadow ? 2 : 1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

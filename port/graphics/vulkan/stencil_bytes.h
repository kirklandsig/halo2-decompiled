/* port/graphics/vulkan/stencil_bytes.h: a depth buffer's stencil bytes, drawn into as colors.

   While something see-through is in view, such as a camouflaged figure, the game saves how much its
   drifting fog covers each pixel (fog_sheets_depth_begin, and the transparent objects' own fog). It has no
   target to spare, so it draws into the depth buffer as a color target and writes blue alone: the stencil
   byte. When a draw tests depth, it uses that same depth buffer. A card cannot use one image as both.

   So a depth buffer's image can have another beside it, with a byte for each pixel. The stencils move
   there for such a draw (port_vk_stencils_part) and stay until something needs them in their own place: a
   stencil test, a clear of some of them or a copy to the memory (port_vk_stencils_join). The depth buffer
   read as colors takes them from where they are (port_vk_depth_words). The card copies the bytes
   without making the caller wait for the copy. Growing the shared buffer can require a wait for
   earlier commands.
   Part of graphics_vulkan.c. */

/* Returns 1 if the card can blend with this factor in the stencil bytes' image, which has blue alone, as its first
   channel. Returns 0 for a factor that takes the target's alpha, which is a part of the depth and not in that image.
   Returns 0 too for one that takes the blend color's own channels, as the first of those is red and not blue */
static int port_vk_factor_of_blue(DWORD factor)
{
	switch (port_vk_blend_factor(factor))
	{
	case VK_BLEND_FACTOR_DST_ALPHA:
	case VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA:
	case VK_BLEND_FACTOR_SRC_ALPHA_SATURATE:
	case VK_BLEND_FACTOR_CONSTANT_COLOR:
	case VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR:
		return 0;
	default:
		return 1;
	}
}

/* Can a draw with these states go to the stencil bytes? It writes blue alone and neither writes depths nor tests
   the stencil. */
static int port_vk_writes_stencils(struct port_pixel_state const *pixel, VkFlags write)
{
	enum { PORT_VK_WRITES_BLUE = 4 };
	return write == PORT_VK_WRITES_BLUE && !pixel->stencil && !(pixel->depth && pixel->writes_depth) &&
		(!pixel->blend || (port_vk_factor_of_blue(pixel->source_factor) && port_vk_factor_of_blue(pixel->destination_factor)));
}

/* the image in use of the depth buffer that a color target lies over exactly, NULL for none */
static struct port_vulkan_image *port_vk_depth_under(struct port_target const *target)
{
	struct port_vulkan_image *image = port_vk_image_at(target->physical);
	return image && image->depth && !target->depth && !target->swizzled && image->physical == target->physical &&
		image->width == target->width && image->height == target->height && image->pitch == target->pitch ? image : NULL;
}

/* Destroys the separate stencil image, its framebuffer, its view and its memory.
   The caller must wait for any commands that still use the image. */
static void port_vk_stencils_forget(struct port_vulkan_image *depth)
{
	struct port_vulkan_image *bytes = depth->stencils;
	depth->stencils = NULL;
	depth->stencils_apart = 0;
	if (!bytes)
		return;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyFramebuffer, bytes->both_framebuffer);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyImageView, bytes->view);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyImage, bytes->image);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, bytes->image_memory);
	free(bytes);
}

/* Creates an empty image for the depth buffer's stencil bytes, its view and its framebuffer.
   Returns 1 on success. On failure it releases anything it creates and returns 0. */
static int port_vk_stencils_make(struct port_vulkan_image *depth)
{
	struct port_vulkan_image *bytes = calloc(1, sizeof(*bytes));
	if (!bytes)
		return 0;
	depth->stencils = bytes;
	bytes->used = 1;
	bytes->stencil_bytes = 1;
	bytes->physical = depth->physical;
	bytes->width = depth->width;
	bytes->height = depth->height;
	bytes->pitch = depth->width * 4;     /* port_vk_copy_region divides pitch by 4 to get the row length in texels.
                                        The stencil image itself uses one byte per texel. */
	bytes->layout = VK_IMAGE_LAYOUT_UNDEFINED;
	if (port_vk_image_with_memory(bytes, VK_FORMAT_R8_UNORM))
	{
		VkImageViewCreateInfo view = port_vk_describe_view(bytes->image, VK_FORMAT_R8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);
		if (port_vk_create_view(&view, &bytes->view) == VK_SUCCESS && port_vk_both_framebuffer(bytes, depth))
			return 1;
	}
	port_vk_stencils_forget(depth);
	return 0;
}

/* Records a stencil copy through the shared buffer in card_words.h.
   With apart set, the separate image receives the current stencil bytes.
   Otherwise they return to the depth buffer. Returns 1 if the copy is
   recorded and updates stencils_apart to identify the destination. */
static int port_vk_stencils_move(struct port_vulkan_image *depth, int apart)
{
	struct port_vulkan_image *from = apart ? depth : depth->stencils, *to = apart ? depth->stencils : depth;
	VkBufferImageCopy regions[2], own, *read = apart ? &regions[1] : &own, *written = apart ? &own : &regions[1];
	/* (The copies need no compute shader, so the first call's result does not matter. The room is as much of the
	   buffer as the conversion of this image takes, so that it grows once) */
	port_vk_words_ready();
	uint32_t const groups = PORT_VK_WORDS_GROUPS(depth->width * depth->height);
	if (!port_vk_words_room(port_vk_depth_buffer_bytes(groups)) || !port_vk_begin())
		return 0;
	port_vk_copy_regions(depth, regions);
	port_vk_copy_region(depth->stencils, &own);
	own.bufferOffset = regions[1].bufferOffset;
	port_vk_words_begin();
	port_vk_layout(from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_words_of_image(from, read, 1);
	port_vk_memory_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT);
	port_vk_layout(to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBufferToImage(port_vk_commands, port_vk_words_buffer, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		written);
	depth->stencils_apart = apart;
	return 1;
}

/* the stencils go to their own image, for a draw into them. 0 where that cannot be */
static int port_vk_stencils_part(struct port_vulkan_image *depth)
{
	return depth->stencils_apart || ((depth->stencils || port_vk_stencils_make(depth)) && port_vk_stencils_move(depth, 1));
}

/* Returns 1 if the stencils are already in the depth buffer's image or the copy back is recorded.
   The copy needs no larger buffer because port_vk_words_room never shrinks it.
   Returns 0 if recording fails, including when the card is lost. */
static int port_vk_stencils_join(struct port_vulkan_image *depth)
{
	return !depth->stencils_apart || port_vk_stencils_move(depth, 0);
}

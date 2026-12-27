/* port/graphics/vulkan/target_textures.h: a target read as a texture from its own image, so that its pixels need not come
   to the memory.
   Part of graphics_vulkan.c. */

/* Creates a texture view of the target image for reads in the format of s.
   The target keeps ownership of the image. The format argument is the linear
   equivalent of s->format. Format 0x1e reads alpha as 1.
   Returns NULL if there is no room or the driver cannot create the view. */
static struct port_vulkan_texture *port_vk_target_view(struct port_sampler const *s, struct port_vulkan_image *held,
	uint64_t draw, DWORD format)
{
	struct port_vulkan_texture *texture = port_vk_texture_room(0, draw);
	VkImageViewCreateInfo view_info;
	if (!texture)
		return NULL;
	memset(texture, 0, sizeof(*texture));
	memset(&view_info, 0, sizeof(view_info));
	view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	view_info.image = held->image;
	view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
	view_info.format = VK_FORMAT_B8G8R8A8_UNORM;
	if (format == 0x1e)
		view_info.components.a = VK_COMPONENT_SWIZZLE_ONE;
	view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	view_info.subresourceRange.levelCount = 1;
	view_info.subresourceRange.layerCount = 1;
	if (port_vk_create_view(&view_info, &texture->view) != VK_SUCCESS)
	{
		texture->view = VK_NULL_HANDLE;
		return NULL;
	}
	texture->used = 1;
	texture->filled = 1;
	texture->target = held;
	texture->image = held->image;
	texture->bits = s->bits;
	texture->format = s->format;
	texture->width = s->width;
	texture->height = s->height;
	texture->pitch = s->pitch;
	texture->size = s->size;
	texture->levels = 1;
	return texture;
}

/* The texture for a target that the game reads, or NULL where S is no target's texture or the card cannot read it so. It
   has to be the target's whole surface, read as raw depths for a shadow map or as colors:

   - in rows: 0x12, or 0x1e, which reads its alpha as 1;
   - swizzled: 0x06 or 0x07, the twins of those. The image holds level 0 in rows, as the texture's coordinates address it.
     Where more levels are read, each is a target too, and a copy holds them all.

   Such levels, a depth buffer and the target that this draw draws into are read through a copy (target_copies.h). draw:
   this draw's number; drawing: the address of its target */
static struct port_vulkan_texture *port_vk_target_texture(struct port_sampler const *s, uint64_t draw,
	DWORD drawing)
{
	struct port_vulkan_image *held = port_vk_image_at(s->physical);
	struct port_vulkan_texture *texture = NULL;
	DWORD format = port_format_linear_of(s->format);
	int i;
	/* a shadow map: a depth target read through the shadow compare, whose depths port_vk_texture_of asks
	   for raw (PORT_SHADOW_RAW) */
	if (held && held->depth && s->format == PORT_SHADOW_FORMAT && s->shadow_function == PORT_SHADOW_RAW &&
		!s->cube && !s->volume && held->physical == s->physical && held->width == s->width &&
		held->height == s->height)
	{
		if (!s->linear || s->swizzled || s->mip_reads || held->pitch != s->pitch)
		{
			port_vk_depth_reads_of[1].left++;
			return NULL;
		}
		return port_vk_depth_colour(s, held, draw, PORT_SHADOW_FORMAT);
	}
	if (!held || s->cube || s->volume || s->palette || (format != 0x12 && format != 0x1e) ||
		held->physical != s->physical || held->width != s->width || held->height != s->height)
		return NULL;
	/* the depth buffer read as colours: in rows alone */
	if (held->depth)
	{
		if (!s->linear || s->swizzled || format != s->format || held->pitch != s->pitch)
		{
			port_vk_depth_reads_of[0].left++;
			return NULL;
		}
		return port_vk_depth_colour(s, held, draw, format);
	}
	/* format is the linear equivalent of s->format. A difference here
	   identifies 0x06 or 0x07, the swizzled forms of 0x12 and 0x1e. */
	if (held->swizzled && s->swizzled && format != s->format && s->mip_reads)
		return port_vk_target_levels(s, held, draw, format);
	if (held->swizzled ? !s->swizzled || format == s->format :
		!s->linear || format != s->format || held->pitch != s->pitch)
		return NULL;

	/* The draw needs the target's pixels as they are before it writes. */
	if (held->physical == drawing)
		return port_vk_target_snapshot(s, held, draw, format);

	/* the view that an earlier read in this format made, or a new one */
	for (i = 0; i < port_vk_texture_top && !texture; i++)
		if (port_vk_textures[i].used && port_vk_textures[i].target == held && port_vk_textures[i].format == s->format)
			texture = &port_vk_textures[i];
	if (!texture && !(texture = port_vk_target_view(s, held, draw, format)))
		return NULL;
	/* what the game wrote into its memory goes to the image first */
	if (!port_vk_bring_memory(held) || !port_vk_begin())
		return NULL;
	port_vk_layout(held, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	texture->used_at = draw;
	port_vk_pixel_count[PORT_VKP_TARGET_READS]++;
	return texture;
}

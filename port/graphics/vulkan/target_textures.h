/* port/graphics/vulkan/target_textures.h: a target read as a texture from its own image */

/* a render target the game reads as a texture, where the texture is the
   target's whole surface in the format the target is drawn in (32 bits,
   linear; 0x1e reads its alpha as 1): read from the target's own image,
   which holds what the backend drew, through a view of the texture's
   format, so its pixels need not come to the memory. So is a
   swizzled target read as its swizzled texture (0x06 or 0x07, the twins
   of 0x12 and 0x1e) with no level past level 0 read: the image holds the
   level in rows, as the texture's coordinates address it. With more levels
   read, a copy of the images each level has (port_vk_target_levels). NULL
   when it is not such a texture. */
static struct port_vulkan_texture *port_vk_target_texture(struct port_sampler const *s, uint64_t draw,
	DWORD drawing)
{
	struct port_vulkan_image *held = port_vk_image_at(s->physical);
	struct port_vulkan_texture *texture = NULL;
	VkImageViewCreateInfo view_info;
	DWORD format = port_format_linear_of(s->format);
	int i;
	/* a shadow map: a depth target read as a depth texture of its own size and pitch through the
	   shadow compare, whose depths port_vk_texture_of asks for raw (PORT_SHADOW_RAW). The card
	   makes them from the depth image, as it does the depth buffer's words (port_vk_depth_colour) */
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
	/* the depth buffer read as a linear 32-bit colour texture
	   of its own size and pitch: its words made on the host device */
	if (held->depth)
	{
		if (!s->linear || s->swizzled || format != s->format || held->pitch != s->pitch)
		{
			port_vk_depth_reads_of[0].left++;
			return NULL;
		}
		return port_vk_depth_colour(s, held, draw, format);
	}
	if (held->swizzled && s->swizzled && format != s->format && s->mip_reads)
		return port_vk_target_levels(s, held, draw, format);
	if (held->swizzled ? !s->swizzled || format == s->format :
		!s->linear || format != s->format || held->pitch != s->pitch)
		return NULL;
	/* the target this draw draws into: a copy of it */
	if (held->physical == drawing)
		return port_vk_target_snapshot(s, held, draw, format);
	for (i = 0; i < port_vk_texture_top && !texture; i++)
		if (port_vk_textures[i].used && port_vk_textures[i].target == held && port_vk_textures[i].format == s->format)
			texture = &port_vk_textures[i];
	if (!texture)
	{
		texture = port_vk_texture_room(0, draw);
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
	}
	/* what the game wrote into its memory goes to the image first; then
	   the image is read by the fragment shaders */
	if (!port_vk_bring_memory(held) || !port_vk_begin())
		return NULL;
	port_vk_layout(held, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	texture->used_at = draw;
	port_vk_pixel_count[PORT_VKP_TARGET_READS]++;
	return texture;
}

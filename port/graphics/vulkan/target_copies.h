/* port/graphics/vulkan/target_copies.h: a target read as a texture through a copy that the card makes. Three kinds need one:
   the target that the draw itself draws into, read as it was before the draw, a picture drawn a level at a time, each
   level of which is a target of its own; and a depth buffer, whose words are read as colours or as depths. The copy lies
   in the texture table like any texture and is kept for the next time. At the end is the same work for a depth buffer's
   image that is parked: its words go to the carry buffer.
   Part of graphics_vulkan.c. */

static void port_vk_texture_layout(VkCommandBuffer commands, struct port_vulkan_texture *texture, uint32_t layout);

/* what the copy holds: a colour target as it was before the draw; the targets that are a texture's levels; a depth
   buffer's words as colours; its depths as floats */
enum { PORT_VK_COPY_TARGET, PORT_VK_COPY_LEVELS, PORT_VK_COPY_DEPTH, PORT_VK_COPY_RAW };

/* Finds a reusable copy of this size, format and level count, or returns NULL.
   A snapshot of the draw's own target can reuse another target's copy. Depth and mip levels
   need the same source image too, as two stages of one draw may need separate copies of the same size. */
static struct port_vulkan_texture *port_vk_copy_kept(struct port_sampler const *s, struct port_vulkan_image const *held,
	int kind)
{
	int i;
	for (i = 0; i < port_vk_texture_top; i++)
	{
		struct port_vulkan_texture *texture = &port_vk_textures[i];
		if (texture->used && texture->format == s->format && texture->width == held->width &&
			texture->height == held->height && texture->levels == (kind == PORT_VK_COPY_LEVELS ? s->mip_levels : 1) &&
			(kind <= PORT_VK_COPY_LEVELS ? texture->snapshot : texture->depth_copy) &&
			(kind == PORT_VK_COPY_TARGET || texture->snapshot_of == held))
			return texture;
	}
	return NULL;
}

/* Allocates a texture for shaders to read copies of the target, or returns NULL on failure.
   Its view makes linear XRGB8888 opaque. For raw depths, all channels read the same float,
   as in the software path (PORT_SHADOW_RAW). */
static struct port_vulkan_texture *port_vk_copy_make(struct port_sampler const *s, struct port_vulkan_image const *held,
	uint64_t draw, DWORD format, int kind)
{
	enum { base_bytes_per_pixel = 4, bytes_per_pixel_with_mips = 6 };
	DWORD const levels = kind == PORT_VK_COPY_LEVELS ? s->mip_levels : 1;
	size_t const estimate = levels > 1 ? bytes_per_pixel_with_mips : base_bytes_per_pixel;
	struct port_vulkan_texture *texture = port_vk_texture_room((size_t)held->width * held->height * estimate, draw);
	VkImageCreateInfo image_info;
	VkImageViewCreateInfo view_info;
	VkMemoryRequirements requirements;
	if (!texture)
		return NULL;
	memset(texture, 0, sizeof(*texture));
	memset(&image_info, 0, sizeof(image_info));
	image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	image_info.imageType = VK_IMAGE_TYPE_2D;
	image_info.format = kind == PORT_VK_COPY_RAW ? VK_FORMAT_R32_SFLOAT : VK_FORMAT_B8G8R8A8_UNORM;
	image_info.extent.width = held->width;
	image_info.extent.height = held->height;
	image_info.extent.depth = 1;
	image_info.mipLevels = levels;
	image_info.arrayLayers = 1;
	image_info.samples = VK_SAMPLE_COUNT_1_BIT;
	image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
	image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	memset(&view_info, 0, sizeof(view_info));
	view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
	view_info.format = image_info.format;
	if (kind == PORT_VK_COPY_RAW)
		view_info.components.r = view_info.components.g = view_info.components.b = view_info.components.a =
			VK_COMPONENT_SWIZZLE_R;
	else if (format == 0x1e)
		view_info.components.a = VK_COMPONENT_SWIZZLE_ONE;
	view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	view_info.subresourceRange.levelCount = levels;
	view_info.subresourceRange.layerCount = 1;
	if (!port_vk_image_make(&image_info, &texture->image))
	{
		memset(texture, 0, sizeof(*texture));
		return NULL;
	}
	vkGetImageMemoryRequirements(port_vk_device, texture->image, &requirements);
	view_info.image = texture->image;
	if (!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &texture->memory) ||
		vkBindImageMemory(port_vk_device, texture->image, texture->memory, 0) != VK_SUCCESS ||
		port_vk_create_view(&view_info, &texture->view) != VK_SUCCESS)
	{
		vkDestroyImage(port_vk_device, texture->image, NULL);
		if (texture->memory)
			vkFreeMemory(port_vk_device, texture->memory, NULL);
		memset(texture, 0, sizeof(*texture));
		return NULL;
	}
	texture->used = 1;
	texture->filled = 1;
	texture->snapshot = kind <= PORT_VK_COPY_LEVELS;
	texture->depth_copy = !texture->snapshot;
	texture->raw_depths = kind == PORT_VK_COPY_RAW;
	texture->format = s->format;
	texture->width = held->width;
	texture->height = held->height;
	texture->levels = levels;
	texture->layers = 1;
	texture->layout = VK_IMAGE_LAYOUT_UNDEFINED;
	texture->bytes = (size_t)requirements.size;
	port_vk_texture_held(texture);
	return texture;
}

/* Reuse a matching copy or make room for one. Return NULL if allocation fails. */
static inline __attribute__((always_inline)) struct port_vulkan_texture *port_vk_copy_texture(
	struct port_sampler const *s, struct port_vulkan_image const *held, uint64_t draw, DWORD format, int kind)
{
	struct port_vulkan_texture *texture = port_vk_copy_kept(s, held, kind);
	return texture ? texture : port_vk_copy_make(s, held, draw, format, kind);
}

/* Returns 1 if another stage of this draw already copied this image into the texture. */
static inline __attribute__((always_inline)) int port_vk_copy_used_by_draw(struct port_vulkan_texture const *texture,
	struct port_vulkan_image const *held, uint64_t draw)
{
	return texture && texture->snapshot_of == held && texture->snapshot_at == draw && texture->used_at == draw;
}

/* Copy the whole target to the requested mip level of the texture.
   The layout barriers order successive copies into the same texture. */
static void port_vk_copy_level(struct port_vulkan_image *image, struct port_vulkan_texture *texture, DWORD level)
{
	VkImageCopy region;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_texture_layout(port_vk_commands, texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	memset(&region, 0, sizeof(region));
	region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.srcSubresource.layerCount = 1;
	region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.dstSubresource.mipLevel = level;
	region.dstSubresource.layerCount = 1;
	region.extent.width = image->width;
	region.extent.height = image->height;
	region.extent.depth = 1;
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyImage(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, texture->image,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
}

/* a render target read as a texture by a draw into that same target, as once a frame in the menus: the
   game draws over the back buffer with the back buffer's own pixels on a stage. The card copies the
   image, as it is before the draw, into one kept for each size and format, and the draw reads that.
   NULL when it could not be made (the caller then goes through the memory) */
static struct port_vulkan_texture *port_vk_target_snapshot(struct port_sampler const *s,
	struct port_vulkan_image *held, uint64_t draw, DWORD format)
{
	struct port_vulkan_texture *texture = port_vk_copy_texture(s, held, draw, format, PORT_VK_COPY_TARGET);
	if (port_vk_copy_used_by_draw(texture, held, draw))
		return texture;
	/* what the game wrote into the target's memory goes to its image first */
	if (!texture || !port_vk_bring_memory(held) || !port_vk_begin())
		return NULL;
	port_vk_copy_level(held, texture, 0);
	port_vk_texture_layout(port_vk_commands, texture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	texture->snapshot_of = held;
	texture->snapshot_at = draw;
	texture->used_at = draw;
	port_vk_pixel_count[PORT_VKP_TARGET_READS]++;
	port_vk_carry_count[PORT_CARRY_SNAPSHOTS]++;
	return texture;
}

/* Returns one texture on the card that combines the target images, with held at level 0.
   render_target_fill_levels draws each mip level into a separate target.
   The copy stays valid until a level changes. Reusing it avoids a wait for each
   level when many draws read the same light's texture.
   Returns NULL if a level lacks a matching image or the copy fails. */
static struct port_vulkan_texture *port_vk_target_levels(struct port_sampler const *s,
	struct port_vulkan_image *held, uint64_t draw, DWORD format)
{
	struct port_vulkan_image *images[PORT_SAMPLER_LEVELS];
	struct port_vulkan_texture *texture;
	unsigned long changes = 0;
	DWORD level;
	images[0] = held;
	for (level = 1; level < s->mip_levels; level++)
	{
		struct port_sampler_level const *mip = &s->mips[level];
		images[level] = port_vk_image_at(s->physical + mip->offset);
		if (!images[level] || !images[level]->swizzled || images[level]->physical != s->physical + mip->offset ||
			images[level]->width != mip->width || images[level]->height != mip->height)
			return NULL;
	}
	/* (what the game wrote into a level's memory goes to its image first) */
	for (level = 0; level < s->mip_levels; level++)
		if (!port_vk_bring_memory(images[level]))
			return NULL;
	texture = port_vk_copy_texture(s, held, draw, format, PORT_VK_COPY_LEVELS);
	if (!texture || !port_vk_begin())
		return NULL;
	/* (the stamps are one clock's, so the latest stands for them all) */
	for (level = 0; level < s->mip_levels; level++)
		if (images[level]->changes > changes)
			changes = images[level]->changes;
	if (texture->snapshot_of != held || texture->snapshot_changes != changes)
	{
		for (level = 0; level < s->mip_levels; level++)
			port_vk_copy_level(images[level], texture, level);
		port_vk_texture_layout(port_vk_commands, texture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		texture->snapshot_of = held;
		texture->snapshot_changes = changes;
	}
	texture->snapshot_at = draw;
	texture->used_at = draw;
	port_vk_pixel_count[PORT_VKP_TARGET_READS]++;
	return texture;
}

/* reads of a depth buffer's words, and of a shadow map's raw depths, for the notes
   (port_vulkan_depth_colour_counts, port_vulkan_shadow_raw_counts) */
static struct
{
	unsigned long made, left, again;   /* made on the card, left to the way through the memory, made at an earlier draw */
} port_vk_depth_reads_of[2];

/* A depth buffer read as a 32-bit colour texture, as a draw of the menus does once a frame. Each texel
   is the depth buffer's word there (PORT_DEPTH_WORD): the stencil is its blue, the depth's three bytes
   are its green, red and alpha. The card makes the words itself (card_words.h) and copies them into an
   image kept for each depth buffer and format. A shadow map's raw depths are made the same way. NULL
   when it cannot be done here (the caller then takes the way through the memory) */
static struct port_vulkan_texture *port_vk_depth_colour(struct port_sampler const *s,
	struct port_vulkan_image *held, uint64_t draw, DWORD format)
{
	int const raw = format == PORT_SHADOW_FORMAT, kind = raw ? PORT_VK_COPY_RAW : PORT_VK_COPY_DEPTH;
	struct port_vulkan_texture *texture;
	VkBufferImageCopy region;
	if (!port_vk_depth_words_ready(held))
	{
		port_vk_depth_reads_of[raw].left++;
		return NULL;
	}
	texture = port_vk_copy_texture(s, held, draw, format, kind);
	if (port_vk_copy_used_by_draw(texture, held, draw))
		return texture;
	/* what the game wrote into the depth buffer's memory goes to its
	   image first */
	if (!texture || !port_vk_bring_memory(held) || !port_vk_begin())
		return NULL;
	/* the copy of an earlier draw, and the image has not changed since (every
	   draw of a light pass reads the one shadow map) */
	if (texture->snapshot_of == held && texture->snapshot_changes == held->changes)
	{
		texture->snapshot_at = draw;
		texture->used_at = draw;
		port_vk_depth_reads_of[raw].again++;
		return texture;
	}
	memset(&region, 0, sizeof(region));
	region.bufferOffset = port_vk_depth_words(held, raw);
	region.bufferRowLength = held->width;
	region.bufferImageHeight = held->height;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.imageSubresource.layerCount = 1;
	region.imageExtent.width = held->width;
	region.imageExtent.height = held->height;
	region.imageExtent.depth = 1;
	port_vk_memory_barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
	port_vk_texture_layout(port_vk_commands, texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBufferToImage(port_vk_commands, port_vk_words_buffer, texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		1, &region);
	port_vk_texture_layout(port_vk_commands, texture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	texture->snapshot_of = held;
	texture->snapshot_at = draw;
	texture->snapshot_changes = held->changes;
	texture->used_at = draw;
	port_vk_pixel_count[PORT_VKP_TARGET_READS]++;
	port_vk_depth_reads_of[raw].made++;
	return texture;
}

static unsigned long port_vk_depth_carried;      /* depth images carried, for the notes */

/* a depth image that is parked: its words go into the carry buffer, to where the memory has them,
   recorded with no wait. Not with the check (the memory keeps its own copy), nor for an image whose
   rows do not lie as the memory's. 1 when carried */
static int port_vk_depth_carry(struct port_vulkan_image *image)
{
	if (!image->depth || image->swizzled || image->shadow || image->pitch != image->width * 4 ||
		image->physical >= PORT_VULKAN_CARRY_BYTES ||
		(uint64_t)image->pitch * image->height > PORT_VULKAN_CARRY_BYTES - image->physical)
		return 0;
	if (!port_vk_carry_ready() || !port_vk_depth_words_ready(image) || !port_vk_begin() ||
		!port_vk_ranges_add(&port_vk_carried, image->physical, image->physical + image->pitch * image->height))
		return 0;
	port_vk_words_carry(image, port_vk_depth_words(image, 0));
	port_vk_depth_carried++;
	return 1;
}

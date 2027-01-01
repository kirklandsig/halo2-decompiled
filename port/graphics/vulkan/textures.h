/* port/graphics/vulkan/textures.h supplies texture images to each stage of a draw.
   Start at port_vk_texture_of. It tries a render target or a copy on the card first.
   Otherwise it makes an image from game memory on the first read and looks it up on later draws.
   The game can change a texture without notice. When space permits, the port keeps a copy
   of the source bytes and refills the image when they change (../docs/vulkan.md, "Textures").
   In the exact way the shaders get the software path's texel values. In the lighter way
   (port_vk_light, ../docs/shaders.md) the card usually filters, and the texels may be rounded to bytes.
   The shader still filters shadow comparisons and the reads selected by port_vk_light_by_hand.
   Part of graphics_vulkan.c. */

/* Returns the number of layers a texture needs. A flat texture takes one, a cube map six in the software
   path's order (+x, -x, +y, -y, +z, -z), and a volume one per slice of level 0. The exact way keeps every
   mip level the sampler finds. Each dimension halves down to one. Each volume level fills only as many
   layers as its depth requires. The shader chooses the face or slices and fetches and weights the texels
   as the software path does (graphics_lod.h). The lighter way uses the card's native cube maps and volumes
   so the card does the filtering. */
static uint32_t port_vk_texture_layers(struct port_sampler const *s)
{
	return s->volume ? (s->depth ? s->depth : 1) : s->cube ? 6 : 1;
}

/* Returns how many faces or slices one mip level has. faces is the count at level 0.
   Volume levels shrink to one slice. Flat textures and cube maps keep the same faces at every level. */
PORT_VK_INLINE DWORD port_vk_level_layers(struct port_sampler const *s, DWORD level, DWORD faces)
{
	if (!level || !s->volume)
		return faces;
	return s->mips[level].depth ? s->mips[level].depth : 1;
}

/* Pack the sampler kind and channel signs into the texture key. */
PORT_VK_INLINE int port_vk_sampler_kind(struct port_sampler const *s)
{
	return s->kind | (int)(s->signs << 8);
}

/* Clear a texture entry and record the sampler and texel encoding.
   Four bytes or four packed neighbors (PORT_VK_FOURS) need a divisor per channel.
   Four floats (16 bytes) need none. */
static void port_vk_texture_init_from_sampler(struct port_vulkan_texture *texture, struct port_sampler const *s,
	DWORD texel_bytes, float const divisors[4])
{
	memset(texture, 0, sizeof(*texture));
	texture->used = 1;
	texture->biased = port_vk_light && texel_bytes == PORT_VK_BYTE_TEXEL ? s->signs & 15 : 0;
	texture->texel_bytes = texel_bytes == PORT_VK_BYTE_TEXEL || texel_bytes == PORT_VK_FOURS ?
		texel_bytes : PORT_VK_FLOAT_TEXEL;
	if (texture->texel_bytes != PORT_VK_FLOAT_TEXEL)
		memcpy(texture->divisors, divisors, sizeof(texture->divisors));
	texture->bits = s->bits;
	texture->palette = s->palette;
	texture->format = s->format;
	texture->kind = port_vk_sampler_kind(s);
	texture->width = s->width;
	texture->height = s->height;
	texture->pitch = s->pitch;
	texture->size = s->size;
	texture->face_bytes = s->face_bytes;
	texture->levels = s->mip_levels ? s->mip_levels : 1;
	texture->cube = s->cube;
	texture->volume = s->volume;
	texture->depth = s->depth;
	texture->layers = port_vk_texture_layers(s);
	texture->swizzled = s->swizzled;
	texture->layout = VK_IMAGE_LAYOUT_UNDEFINED;
}

/* the texture's image, without memory yet; 0 when the card does not take it */
static int port_vk_texture_image(struct port_vulkan_texture *texture, struct port_sampler const *s, uint32_t format)
{
	VkImageCreateInfo info = port_vk_describe_image(format, s->width, s->height,
		VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
	info.mipLevels = texture->levels;
	info.arrayLayers = texture->layers;
	/* the lighter way's cube maps and volumes are the card's own kinds, for
	   its filter */
	if (port_vk_light && s->volume)
	{
		info.imageType = VK_IMAGE_TYPE_3D;
		info.extent.depth = texture->layers;
		info.arrayLayers = texture->layers = 1;
	}
	else if (port_vk_light && s->cube)
		info.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
	if (port_vk_image_make(&info, &texture->image))
		return 1;
	if (!port_vk_image_kind_fits(info.format, info.imageType, info.flags, info.usage, &info.extent, info.mipLevels,
		info.arrayLayers))
		port_graphics_note("graphics: a texture has more layers, or is larger, than the card takes: its draws are the "
			"software path's");
	return 0;
}

/* Give the image its memory and return 1, or 0 on failure. The memory is a place in a block that
   several textures share (port_vk_block_take) or else an allocation of the image's own.
   If the take fails with texture->block set, the place was reserved but the bind failed,
   so no allocation is tried. Count the bytes only after a successful bind. */
PORT_VK_INLINE int port_vk_texture_bind(struct port_vulkan_texture *texture)
{
	VkMemoryRequirements requirements;
	vkGetImageMemoryRequirements(port_vk_device, texture->image, &requirements);
	if (!port_vk_block_take(texture, &requirements) &&
		(texture->block || !port_vk_allocate_and_bind_image(texture->image, &requirements, &texture->memory)))
		return 0;
	texture->bytes = (size_t)requirements.size;
	port_vk_texture_bytes_add(texture);
	return 1;
}

/* Create a view of all levels and layers in the form the shader reads. */
PORT_VK_INLINE int port_vk_texture_view(struct port_vulkan_texture *texture,
	uint32_t format)
{
	VkImageViewCreateInfo view_info = port_vk_describe_view(texture->image, format, VK_IMAGE_ASPECT_COLOR_BIT);
	if (texture->cube || texture->volume)
		view_info.viewType = !port_vk_light ? VK_IMAGE_VIEW_TYPE_2D_ARRAY :
			texture->volume ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_CUBE;
	view_info.subresourceRange.levelCount = texture->levels;
	view_info.subresourceRange.layerCount = texture->layers;
	return port_vk_create_view(&view_info, &texture->view) == VK_SUCCESS;
}

/* Create an empty texture image and its view. texel_bytes gives the encoding: 4 for four bytes,
   PORT_VK_FOURS for four packed neighbors, 16 for four floats (port_vk_texel_encoding).
   With 16, divisors is not read and may be NULL.
   Return 0 on failure. The caller destroys any resources already created. */
static int port_vk_texture_create(struct port_vulkan_texture *texture, struct port_sampler const *s,
	DWORD texel_bytes, float const divisors[4])
{
	uint32_t const format = texel_bytes == PORT_VK_BYTE_TEXEL ? VK_FORMAT_R8G8B8A8_UNORM : texel_bytes == PORT_VK_FOURS ?
		VK_FORMAT_R32G32B32A32_SINT : VK_FORMAT_R32G32B32A32_SFLOAT;
	port_vk_texture_init_from_sampler(texture, s, texel_bytes, divisors);
	return port_vk_texture_image(texture, s, format) && port_vk_texture_bind(texture) &&
		port_vk_texture_view(texture, format);
}

/* Prepare the texture for a copy into it or a read by a fragment shader. */
static void port_vk_texture_layout(VkCommandBuffer commands, struct port_vulkan_texture *texture, uint32_t layout)
{
	VkFlags source_stage, target_stage;
	VkImageMemoryBarrier barrier = port_vk_layout_barrier(texture->image, texture->layout, layout, &source_stage,
		&target_stage);
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.levelCount = texture->levels ? texture->levels : 1;
	barrier.subresourceRange.layerCount = texture->layers ? texture->layers : 1;
	if (commands == port_vk_commands)
		port_vk_close_pass();
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(commands, source_stage, target_stage, 0, 0, NULL, 0, NULL, 1, &barrier);
	texture->layout = layout;
}

/* What it takes to fill a texture's image: its faces, levels and encoding, and two sizes in bytes.
   span includes the gaps between faces and levels in game memory. need counts only the
   decoded bytes in staging, the mapped ring that texels pass through on their way to an image.
   Each face has a run of source bytes per level. For a volume
   faces counts the slices of level zero, and each level has one run for all its slices. */
struct port_vk_texture_upload
{
	DWORD faces, levels, runs;
	size_t span, need;
	DWORD texel_bytes;
	float divisors[4];
};

enum { PORT_VK_SPANS_COUNT, PORT_VK_SPANS_COMPARE, PORT_VK_SPANS_COPY };
enum { PORT_VK_PALETTE_BYTES = PORT_PALETTE_ENTRIES * sizeof(DWORD) };

/* Counts, copies or compares one range of source bytes.
   A difference returns 1 and leaves the offset unchanged.
   Otherwise the offset advances by the size of the range and the function returns 0. */
PORT_VK_INLINE int port_vk_texture_range(int op, unsigned char *kept, size_t *at,
	void const *from, size_t size)
{
	if (op == PORT_VK_SPANS_COMPARE)
	{
		port_vk_memory_compares[PORT_COMPARED_TEXTURE_BYTES] += size;
		if (memcmp(kept + *at, from, size))
			return 1;
	}
	else if (op == PORT_VK_SPANS_COPY)
		memcpy(kept + *at, from, size);
	*at += size;
	return 0;
}

/* Visit all faces of each level, then the palette. Return the byte count for count and copy,
   or 1 for a difference and 0 for a match when comparing. */
static size_t port_vk_texture_spans(struct port_sampler const *s, DWORD levels, DWORD runs, unsigned char *kept,
	int op)
{
	size_t at = 0;
	DWORD level, face;
	for (level = 0; level < levels; level++)
		for (face = 0; face < runs; face++)
		{
			unsigned char const *from = s->bits + (size_t)face * s->face_bytes + (level ? s->mips[level].offset : 0);
			size_t size = level ? s->mips[level].size : s->size;
			if (port_vk_texture_range(op, kept, &at, from, size))
				return 1;
		}
	if (s->palette && port_vk_texture_range(op, kept, &at, s->palette, PORT_VK_PALETTE_BYTES))
		return 1;
	return op == PORT_VK_SPANS_COMPARE ? 0 : at;
}

/* Records that the kept copy matches the memory in the current epoch, and marks the pages those bytes
   lie in (compared_pages.h). A possible change to texture memory usually starts a new epoch
   (graphics_target.h's port_memory_epoch). A busy test of a known range clears the comparison
   epoch of overlapping textures instead. */
static void port_vk_texture_compared(struct port_vulkan_texture *texture)
{
	texture->compared_epoch = port_memory_epoch;
	port_vk_pages_compared(texture->kept_low, (size_t)(texture->kept_high - texture->kept_low));
	if (texture->palette)
		port_vk_pages_compared(texture->palette, PORT_VK_PALETTE_BYTES);
}

/* a texture just filled keeps a copy of its bytes for the next draw's compare; with no room for one
   it is filled again at its next draw */
static void port_vk_texture_keep(struct port_vulkan_texture *texture, struct port_sampler const *s,
	struct port_vk_texture_upload const *upload)
{
	size_t total = port_vk_texture_spans(s, upload->levels, upload->runs, NULL, PORT_VK_SPANS_COUNT);
	texture->kept_low = s->bits;
	texture->kept_high = s->bits + upload->span;
	if (!texture->kept || texture->kept_size != total)
	{
		free(texture->kept);
		texture->kept = malloc(total ? total : 1);
		texture->kept_size = texture->kept ? total : 0;
	}
	if (texture->kept)
		port_vk_texture_spans(s, upload->levels, upload->runs, texture->kept, PORT_VK_SPANS_COPY);
	port_vk_texture_compared(texture);
}

/* ---- a texture found again ----

   Each stage that reads a texture from memory looks for its entry in the table. So a hint is
   looked at first: a slot chosen by the texture's address, which names the
   entry that the last search found. A key has one entry at most, as one is made
   only after the search found none, and it keeps its key until it is destroyed.
   So where the hint's entry has the key, it is the one the search would find */
#define PORT_VK_TEXTURE_HINTS 2048
static unsigned short port_vk_texture_hints[PORT_VK_TEXTURE_HINTS];   /* an entry's index plus 1; 0 none */

/* the search's test of an entry: a used texture the game reads, of the
   sampler's key */
static inline int port_vk_texture_has_key(struct port_vulkan_texture const *entry, struct port_sampler const *s,
	DWORD levels, DWORD texel_bytes)
{
	return entry->used && !entry->target && !entry->snapshot && entry->bits == s->bits && entry->palette == s->palette &&
		entry->format == s->format && entry->kind == port_vk_sampler_kind(s) &&
		entry->width == s->width && entry->height == s->height && entry->pitch == s->pitch &&
		entry->size == s->size && entry->cube == s->cube && entry->face_bytes == s->face_bytes &&
		entry->swizzled == s->swizzled && entry->levels == levels && entry->volume == s->volume &&
		entry->depth == s->depth && entry->texel_bytes == texel_bytes;
}

/* the entry with the sampler's key; NULL for none */
static struct port_vulkan_texture *port_vk_texture_find(struct port_sampler const *s, DWORD levels, DWORD texel_bytes)
{
	uintptr_t const address = (uintptr_t)s->bits;
	unsigned short *hint = &port_vk_texture_hints[((address >> 6) ^ (address >> 15) ^ (address >> 24)) &
		(PORT_VK_TEXTURE_HINTS - 1)];
	int i;
	if (*hint && port_vk_texture_has_key(&port_vk_textures[*hint - 1], s, levels, texel_bytes))
		return &port_vk_textures[*hint - 1];
	for (i = 0; i < port_vk_texture_top; i++)
		if (port_vk_texture_has_key(&port_vk_textures[i], s, levels, texel_bytes))
		{
			*hint = (unsigned short)(i + 1);
			return &port_vk_textures[i];
		}
	return NULL;
}

/* Indices in port_vk_compare_count, reported in this order by port_vulkan_texture_compare_counts. */
enum { PORT_VK_TEXTURES_COMPARED, PORT_VK_TEXTURES_CHANGED, PORT_VK_TEXTURES_CURRENT };

/* Returns 1 if the image still matches the texture in game memory.
   Returns 0 if the saved copy is missing or differs from the source.
   A match lasts for the current memory epoch (port_memory_epoch in graphics_target.h).
   The game may write to memory after checking whether it is busy.
   port_vulkan_memory_marked clears the comparison epoch for overlapping
   textures so the next draw checks their bytes again. */
static int port_vk_texture_unchanged(struct port_vulkan_texture *texture, struct port_sampler const *s, DWORD levels,
	DWORD runs)
{
	int same;
	if (!texture->kept)
		return 0;
	if (texture->compared_epoch == port_memory_epoch)
	{
		port_vk_compare_count[PORT_VK_TEXTURES_CURRENT]++;
		return 1;
	}
	same = texture->kept_size == port_vk_texture_spans(s, levels, runs, NULL, PORT_VK_SPANS_COUNT) &&
		!port_vk_texture_spans(s, levels, runs, texture->kept, PORT_VK_SPANS_COMPARE);
	port_vk_compare_count[PORT_VK_TEXTURES_COMPARED]++;
	port_vk_memory_compares[PORT_COMPARED_TEXTURES]++;
	port_slow_count(PORT_SLOW_COMPARES, 1);
	port_slow_count(PORT_SLOW_COMPARE_BYTES, (unsigned long)texture->kept_size);
	if (same)
		port_vk_texture_compared(texture);
	else
		port_vk_compare_count[PORT_VK_TEXTURES_CHANGED]++;
	return same;
}

/* Decodes the texture's mip levels into the staging ring starting at byte offset at.
   Stores each level's faces or slices together and fills in its copy region.
   Returns 0 if encoding fails or the decoder runs out of scratch space. */
static int port_vk_texture_to_staging(struct port_vulkan_texture const *texture, struct port_sampler const *s,
	DWORD faces, DWORD levels, size_t at, VkBufferImageCopy regions[PORT_SAMPLER_LEVELS])
{
	size_t const texel_size = port_vk_texel_size(texture->texel_bytes);
	DWORD face, level;
	memset(regions, 0, PORT_SAMPLER_LEVELS * sizeof(regions[0]));
	for (level = 0; level < levels && level < PORT_SAMPLER_LEVELS; level++)
	{
		VkExtent2D const extent = port_vk_level_extent(s, level);
		DWORD const layers = port_vk_level_layers(s, level, faces);
		size_t const face_bytes = (size_t)extent.width * extent.height * texel_size;
		regions[level].bufferOffset = at;
		regions[level].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		regions[level].imageSubresource.mipLevel = level;
		regions[level].imageSubresource.layerCount = layers;
		regions[level].imageExtent = (VkExtent3D){ extent.width, extent.height, 1 };
		if (port_vk_light && s->volume)
		{
			regions[level].imageSubresource.layerCount = 1;
			regions[level].imageExtent.depth = layers;
		}
		for (face = 0; face < layers; face++, at += face_bytes)
		{
			unsigned char *out = port_vk_texture_staging_bytes + at;
			if (texture->texel_bytes != PORT_VK_FOURS && texture->texel_bytes != PORT_VK_BYTE_TEXEL)
				port_sampler_decode(s, level, face, (float *)out);
			else if (port_vk_light && port_vk_rounds(s))
			{
				if (!port_vk_texels_rounded(s, level, face, out))
					return 0;
			}
			else if (!port_vulkan_texture_level(s, level, face, texture->divisors, texture->texel_bytes == PORT_VK_FOURS, out))
				return 0;
		}
	}
	return 1;
}

/* Returns the command buffer for the texture upload, or NULL if recording cannot begin.
   If the draw count at the last submission exceeds the number of the last draw to read
   the old pixels, the upload can run before the current commands (port_vk_ahead).
   Equality is not enough because a draw can span submissions.
   Otherwise end the current render pass and record the upload after the earlier reads.
   An upload cannot run inside a pass. Even a new texture goes in the current
   buffer while the last submission's draw count is zero. */
static VkCommandBuffer port_vk_fill_commands(uint64_t last_reading_draw)
{
	if (last_reading_draw < port_vk_draws_given_last)
		return port_vk_ahead();
	port_vk_close_pass();
	return port_vk_commands;
}

/* a texture's place and its image, for a draw that has none yet; NULL when the backend cannot take it */
static struct port_vulkan_texture *port_vk_texture_new(struct port_sampler const *s, size_t need, uint64_t draw,
	DWORD texel_bytes, float const divisors[4])
{
	struct port_vulkan_texture *texture = port_vk_texture_room(need, draw);
	if (!texture)
		return NULL;
	if (!port_vk_texture_create(texture, s, texel_bytes, divisors))
	{
		port_vk_texture_destroy(texture);
		return NULL;
	}
	port_vk_pixel_count[PORT_VKP_TEXTURES_MADE]++;
	if (texel_bytes == PORT_VK_FOURS)
		port_vk_four_counts[PORT_VK_FOURS_MADE]++;
	else
		port_vk_byte_counts[texel_bytes == PORT_VK_BYTE_TEXEL ? PORT_VK_BYTES_MADE : PORT_VK_FLOATS_MADE]++;
	return texture;
}

/* Recreates the texture in the same table slot with four floats per texel.
   Byte encoding can fail because a channel is not an exact multiple of its
   divisor's reciprocal or because the decoder runs out of scratch space.
   Updates *need to the staging size in bytes. A texel of four packed neighbors
   already takes 16 bytes, so its size stays the same.
   Returns 1 on success. On failure it returns 0 and the texture is gone. */
static int port_vk_texture_of_floats(struct port_vulkan_texture *texture, struct port_sampler const *s, uint64_t draw,
	size_t *need)
{
	port_vk_byte_counts[PORT_VK_BYTES_FAILED]++;
	port_graphics_note("graphics: a texture's channel is not a whole number over its divisor: its image made "
		"of four floats, and its format's since (counted)");
	*need = *need / port_vk_texel_size(texture->texel_bytes) * PORT_VK_FLOAT_TEXEL;
	port_vk_texture_destroy(texture);
	if (*need > PORT_VULKAN_STAGING_BYTES || !port_vk_texture_create(texture, s, PORT_VK_FLOAT_TEXEL, NULL))
	{
		port_vk_texture_destroy(texture);
		return 0;
	}
	texture->used_at = draw;
	port_vk_byte_counts[PORT_VK_FLOATS_MADE]++;
	return 1;
}

/* Stages the texels and writes their starting byte offset to *offset.
   Describes each copy in regions. A retry with four floats recalculates
   upload->need. Returns 1 on success or 0 if staging cannot proceed.
   A failed retry can destroy the texture. */
static int port_vk_texture_staged(struct port_vulkan_texture *texture, struct port_sampler const *s, uint64_t draw,
	struct port_vk_texture_upload *upload, size_t *offset, VkBufferImageCopy regions[PORT_SAMPLER_LEVELS])
{
	enum { staging_alignment = 16 };
	size_t const mask = staging_alignment - 1;
	int rounded = port_vk_rounds(s);
	for (;;)
	{
		/* This command buffer's part of the staging ring is full. Go on in the other
		   buffer's part, or wait for the card where both share one (port_vk_ring_turn) */
		if (port_vk_texture_staging_used + upload->need + staging_alignment > PORT_VULKAN_STAGING_BYTES &&
			!port_vk_ring_turn())
			return 0;
		if (!port_vk_begin())
			return 0;
		*offset = PORT_VK_PART * PORT_VULKAN_STAGING_BYTES + ((port_vk_texture_staging_used + mask) & ~mask);
		if (port_vk_texture_to_staging(texture, s, upload->faces, upload->levels, *offset, regions))
			return 1;
		/* A channel cannot be represented exactly with its divisor, or the decoder
		   runs out of scratch space. The exact path uses floats for this format
		   until the port releases the Vulkan device. */
		if (s->format < sizeof(port_vk_bytes_refused))
			port_vk_bytes_refused[s->format] = 1;
		/* The lighter path tries rounded bytes first because small chips cannot
		   filter four floats. If rounded bytes also fail, retry with floats. */
		if (port_vk_light && !rounded)
		{
			rounded = 1;
			texture->divisors[0] = texture->divisors[1] = texture->divisors[2] = texture->divisors[3] = 255.0f;
		}
		else if (!port_vk_texture_of_floats(texture, s, draw, &upload->need))
			return 0;
	}
}

/* Record the upload after any earlier reads and reserve its space in the staging ring. */
PORT_VK_INLINE int port_vk_record_upload(struct port_vulkan_texture *texture,
	uint64_t last_reading_draw, VkBufferImageCopy const *regions, size_t offset, size_t need)
{
	VkCommandBuffer commands = port_vk_fill_commands(last_reading_draw);
	if (!commands)
		return 0;
	port_vk_texture_layout(commands, texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	if (texture->texel_bytes == PORT_VK_BYTE_TEXEL)
		port_vk_byte_counts[PORT_VK_BYTES_FILLED]++;
	else if (texture->texel_bytes == PORT_VK_FOURS)
		port_vk_four_counts[PORT_VK_FOURS_FILLED]++;
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBufferToImage(commands, port_vk_texture_staging, texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		texture->levels, regions);
	port_vk_texture_layout(commands, texture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	port_vk_texture_staging_used = offset - PORT_VK_PART * PORT_VULKAN_STAGING_BYTES + need;
	return 1;
}

/* Create a missing texture, stage its texels and keep the source bytes after recording the upload.
   Protect this draw's textures from eviction. A failed fill may destroy the texture. */
static struct port_vulkan_texture *port_vk_texture_filled(struct port_sampler const *s,
	struct port_vulkan_texture *texture, struct port_vk_texture_upload *upload, uint64_t draw)
{
	VkBufferImageCopy regions[PORT_SAMPLER_LEVELS];
	uint64_t const last_reading_draw = texture ? texture->used_at : 0;
	size_t offset;
	if (!texture)
		texture = port_vk_texture_new(s, upload->need, draw, upload->texel_bytes, upload->divisors);
	if (!texture)
		return NULL;
	texture->used_at = draw;
	if (!port_vk_texture_staged(texture, s, draw, upload, &offset, regions) ||
		!port_vk_record_upload(texture, last_reading_draw, regions, offset, upload->need))
		return NULL;
	port_time_enter(PORT_TIME_COMPARE);
	port_vk_texture_keep(texture, s, upload);
	port_time_leave();
	texture->filled = 1;
	port_vk_pixel_count[PORT_VKP_UPLOADS]++;
	return texture;
}

/* Choose the texel encoding and measure both the source span and the staging space. */
PORT_VK_INLINE void port_vk_measure_texture(struct port_sampler const *s,
	struct port_vk_texture_upload *upload)
{
	DWORD level, texel_size;
	upload->faces = port_vk_texture_layers(s);
	upload->levels = s->mip_levels ? s->mip_levels : 1;
	upload->runs = s->volume ? 1 : upload->faces;
	upload->texel_bytes = port_vk_texel_encoding(s, upload->divisors);
	texel_size = port_vk_texel_size(upload->texel_bytes);
	upload->need = (size_t)s->width * s->height * texel_size * upload->faces;
	upload->span = s->size;
	for (level = 1; level < upload->levels; level++)
	{
		struct port_sampler_level const *mip = &s->mips[level];
		size_t const end = (size_t)mip->offset + mip->size;
		DWORD const layers = port_vk_level_layers(s, level, upload->faces);
		upload->need += (size_t)mip->width * mip->height * texel_size * layers;
		if (end > upload->span)
			upload->span = end;
	}
	upload->span += (size_t)(upload->runs - 1) * s->face_bytes;
}

/* Returns the texture this stage of the draw reads, or NULL if the backend cannot supply it.
   Tries a target image or a copy on the card first, then reuses or uploads an image from memory.
   drawn_physical is the color target's physical address. */
static struct port_vulkan_texture *port_vk_texture_of(struct port_sampler const *s, uint64_t draw,
	DWORD drawn_physical)
{
	struct port_vk_texture_upload upload;
	struct port_vulkan_texture *texture;
	struct port_sampler raw;
	int same;
	if (!s->on || !s->bits || !s->width || !s->height)
		return NULL;
	/* (a software draw still queued may write the texture: a render target) */
	port_raster_wait(PORT_STEP_BACKEND);
	/* a shadow map: its image holds the depths themselves, as the shaders
	   compare each texel's before the filter weighs them
	   (graphics_shader_texture.c's port_shader_sample_shadow) */
	if (s->format == PORT_SHADOW_FORMAT)
	{
		memcpy(&raw, s, sizeof(raw));
		raw.shadow_function = PORT_SHADOW_RAW;
		s = &raw;
	}
	/* a render target, read from its own image or a copy on the card */
	texture = port_vk_target_texture(s, draw, drawn_physical);
	if (texture)
		return texture;

	port_vk_measure_texture(s, &upload);
	if (upload.need > PORT_VULKAN_STAGING_BYTES)
		return NULL;
	/* any other texture within a render target's memory: what the target's
	   image holds, and what is carried there, comes to the memory first */
	if (!port_vk_images_to_memory(s->physical, (DWORD)upload.span, PORT_DOWNLOAD_TEXTURE, 0, s) ||
		!port_vk_carry_access(s->physical, (DWORD)upload.span))
		return NULL;
	texture = port_vk_texture_find(s, upload.levels, upload.texel_bytes);
	port_time_enter(PORT_TIME_COMPARE);
	same = texture && texture->filled && port_vk_texture_unchanged(texture, s, upload.levels, upload.runs);
	port_time_leave();
	if (same)
	{
		texture->used_at = draw;
		return texture;
	}
	port_slow_count(texture ? PORT_SLOW_TEXTURES_AGAIN : PORT_SLOW_TEXTURES, 1);
	port_slow_count(PORT_SLOW_TEXTURE_BYTES, (unsigned long)upload.need);
	port_time_enter(PORT_TIME_TEXTURE);
	texture = port_vk_texture_filled(s, texture, &upload, draw);
	port_time_leave();
	return texture;
}

/* Marks textures whose bytes or palette overlap this memory and returns the number newly marked.
   Clearing a texture's comparison epoch makes its next draw compare its bytes with the saved copy, or fill it again if
   there was no memory for a copy (port_vk_texture_unchanged).
   Textures whose epoch is already clear do not count again. */
unsigned port_vulkan_memory_marked(void const *bits, size_t bytes)
{
	BYTE const *low = (BYTE const *)bits, *high = low + bytes;
	unsigned marked = 0;
	size_t from, to;
	int inside, i;
	pthread_mutex_lock(&port_vulkan_lock);
	/* no compared texture in any page asked (compared_pages.h): none to mark */
	inside = port_vk_video_part(low, high, &from, &to);
	if (inside && port_vk_busy_pages_wanted() &&
		!port_vk_pages(from / PORT_VK_PAGE, (to - 1) / PORT_VK_PAGE + 1, PORT_VK_PAGES_LOOK))
	{
		pthread_mutex_unlock(&port_vulkan_lock);
		return 0;
	}
	if (port_vulkan_state > 0)
	{
		for (i = 0; i < port_vk_texture_top; i++)
		{
			struct port_vulkan_texture *texture = &port_vk_textures[i];
			BYTE const *palette = (BYTE const *)texture->palette;
			if (!texture->used || !texture->compared_epoch)
				continue;
			if ((texture->kept_low < high && low < texture->kept_high) ||
				(palette && palette < high && low < palette + PORT_VK_PALETTE_BYTES))
			{
				texture->compared_epoch = 0;
				marked++;
			}
		}
		/* no compared texture is left on a page that was asked about as a whole */
		if (from < to)
			port_vk_pages((from + PORT_VK_PAGE - 1) / PORT_VK_PAGE, to / PORT_VK_PAGE, PORT_VK_PAGES_CLEAR);
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return marked;
}

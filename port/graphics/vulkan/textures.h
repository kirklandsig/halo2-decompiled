/* port/graphics/vulkan/textures.h supplies texture images to each stage of a draw.
   Start at port_vk_texture_of. It tries a render target or a copy on the card first.
   Otherwise it makes an image from game memory on the first read and looks it up on later draws.
   The game can change a texture without notice. The port keeps a copy of the source bytes
   and refills the image when they change (docs/vulkan.md, "Textures").
   The port_vk_back_kind functions count copies from render targets back to game memory
   and group them by reason for the diagnostic notes.
   Part of graphics_vulkan.c. */

/* Returns the number of layers a texture needs. A flat texture takes one, a cube map six in the software
   path's order (+x, -x, +y, -y, +z, -z), and a volume one per slice of level 0. The exact path keeps every
   mip level the sampler finds. Each dimension halves down to one. Each volume level fills only as many
   layers as its depth requires. The shader chooses the face or slices and fetches and weights the texels
   as the software path does (graphics_lod.h). The lighter path uses the card's native cube maps and volumes
   so the card does the filtering. */
static uint32_t port_vk_texture_layers(struct port_sampler const *s)
{
	return s->volume ? (s->depth ? s->depth : 1) : s->cube ? 6 : 1;
}

/* Volume levels shrink to one slice. Flat textures and cube maps keep the same faces at every level. */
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

/* what the sampler says of the texture, kept with it. texel_bytes: 4 an image of bytes, PORT_VK_FOURS one of
   fours, both with their channels' divisors (port_vk_texture_divisors); 16 one of four floats */
static void port_vk_texture_told(struct port_vulkan_texture *texture, struct port_sampler const *s, DWORD texel_bytes,
	float const divisors[4])
{
	memset(texture, 0, sizeof(*texture));
	texture->used = 1;
	texture->biased = port_vk_light && texel_bytes == 4 ? s->signs & 15 : 0;
	texture->texel_bytes = texel_bytes == 4 || texel_bytes == PORT_VK_FOURS ? texel_bytes : 16;
	if (texture->texel_bytes != 16)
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
	VkImageCreateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	info.imageType = VK_IMAGE_TYPE_2D;
	info.format = format;
	info.extent.width = s->width;
	info.extent.height = s->height;
	info.extent.depth = 1;
	info.mipLevels = texture->levels;
	info.arrayLayers = texture->layers;
	info.samples = VK_SAMPLE_COUNT_1_BIT;
	info.tiling = VK_IMAGE_TILING_OPTIMAL;
	info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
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

/* Bind the image to a block or its own allocation and count the bytes only after a successful bind. */
static inline __attribute__((always_inline)) int port_vk_texture_bind(struct port_vulkan_texture *texture)
{
	VkMemoryRequirements requirements;
	vkGetImageMemoryRequirements(port_vk_device, texture->image, &requirements);
	if (!port_vk_block_take(texture, &requirements) &&
		(texture->block || !port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &texture->memory) ||
		vkBindImageMemory(port_vk_device, texture->image, texture->memory, 0) != VK_SUCCESS))
		return 0;
	texture->bytes = (size_t)requirements.size;
	port_vk_texture_held(texture);
	return 1;
}

/* Create a view of all levels and layers in the form the shader reads. */
static inline __attribute__((always_inline)) int port_vk_texture_view(struct port_vulkan_texture *texture,
	uint32_t format)
{
	VkImageViewCreateInfo view_info;
	memset(&view_info, 0, sizeof(view_info));
	view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	view_info.image = texture->image;
	if (!texture->cube && !texture->volume)
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
	else if (!port_vk_light)
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
	else
		view_info.viewType = texture->volume ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_CUBE;
	view_info.format = format;
	view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	view_info.subresourceRange.levelCount = texture->levels;
	view_info.subresourceRange.layerCount = texture->layers;
	return port_vk_create_view(&view_info, &texture->view) == VK_SUCCESS;
}

/* the image and its view, with nothing in it yet; 0 when the card does not take
   it (the caller destroys what was made). texel_bytes and divisors: as port_vk_texture_told has them */
static int port_vk_texture_create(struct port_vulkan_texture *texture, struct port_sampler const *s,
	DWORD texel_bytes, float const divisors[4])
{
	uint32_t const format = texel_bytes == 4 ? VK_FORMAT_R8G8B8A8_UNORM : texel_bytes == PORT_VK_FOURS ?
		VK_FORMAT_R32G32B32A32_SINT : VK_FORMAT_R32G32B32A32_SFLOAT;
	port_vk_texture_told(texture, s, texel_bytes, divisors);
	return port_vk_texture_image(texture, s, format) && port_vk_texture_bind(texture) &&
		port_vk_texture_view(texture, format);
}

/* a texture image to the layout the next command needs, in the commands that
   one goes into: written by a copy, or read by the fragment shaders */
static void port_vk_texture_layout(VkCommandBuffer commands, struct port_vulkan_texture *texture, uint32_t layout)
{
	VkImageMemoryBarrier barrier;
	VkFlags source_stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, source_access = 0, target_stage, target_access;
	if (texture->layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
	{
		source_stage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
		source_access = VK_ACCESS_SHADER_READ_BIT;
	}
	else if (texture->layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
	{
		source_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		source_access = VK_ACCESS_TRANSFER_WRITE_BIT;
	}
	if (layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
	{
		target_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		target_access = VK_ACCESS_TRANSFER_WRITE_BIT;
	}
	else
	{
		target_stage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
		target_access = VK_ACCESS_SHADER_READ_BIT;
	}
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.srcAccessMask = source_access;
	barrier.dstAccessMask = target_access;
	barrier.oldLayout = texture->layout;
	barrier.newLayout = layout;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = texture->image;
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.levelCount = texture->levels ? texture->levels : 1;
	barrier.subresourceRange.layerCount = texture->layers ? texture->layers : 1;
	if (commands == port_vk_commands)
		port_vk_close_pass();
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(commands, source_stage, target_stage, 0, 0, NULL, 0, NULL, 1, &barrier);
	texture->layout = layout;
}

/* span includes the gaps between faces and levels in game memory. need counts only the
   decoded bytes in staging. Each face has a run of source bytes per level. For a volume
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

/* Process one range and advance the offset in the packed copy. Return 1 at the first difference. */
static inline __attribute__((always_inline)) int port_vk_texture_range(int op, unsigned char *kept, size_t *at,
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

/* the kept copy is the memory's bytes in this epoch, which is noted, and so are the pages they lie in
   (compared_pages.h) */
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

/* ---- the copies back to the memory, by kind, for the notes ----

   A texture read of a render target's memory, a clear of some channels, or another target over the
   memory may ask for one (port_vulkan_back_kinds_text). The first eight kinds seen are kept, each with
   its count, and the copies of any later kind are counted together */
struct port_vk_back_kind
{
	int what;                            /* PORT_DOWNLOAD_TEXTURE, PORT_DOWNLOAD_CLEAR or PORT_DOWNLOAD_RETIRED */
	DWORD target_width, target_height, target_pitch;
	int target_depth, target_swizzled;
	/* a texture read: the texture's place within the target's memory and
	   its shape; a clear: the channels' mask in format */
	DWORD offset, format, width, height, pitch, levels;
	int linear, swizzled, cube, volume, palette;
	/* an image parked for another target: that target's place (offset, from
	   the image's start), shape (width, height, pitch) and kind */
	int other_depth, other_swizzled;
	unsigned long count;
};
#define PORT_VK_BACK_KINDS 8
static struct port_vk_back_kind port_vk_back_kinds[PORT_VK_BACK_KINDS];
static unsigned long port_vk_back_kinds_other;

static void port_vk_back_kind_add(struct port_vk_back_kind *added);

/* Start a copy report with the reason and the target whose pixels went back to memory. */
static inline __attribute__((always_inline)) void port_vk_back_kind_init(struct port_vk_back_kind *kind,
	struct port_vulkan_image const *image, int what)
{
	memset(kind, 0, sizeof(*kind));
	kind->what = what;
	kind->target_width = image->width;
	kind->target_height = image->height;
	kind->target_pitch = image->pitch;
	kind->target_depth = image->depth;
	kind->target_swizzled = image->swizzled;
}

static void port_vk_back_kind_count(int what, struct port_vulkan_image const *held, struct port_sampler const *s,
	DWORD mask)
{
	struct port_vk_back_kind kind;
	port_vk_back_kind_init(&kind, held, what);
	if (s)
	{
		kind.offset = s->physical - held->physical;
		kind.format = s->format;
		kind.width = s->width;
		kind.height = s->height;
		kind.pitch = s->pitch;
		kind.levels = s->mip_reads ? (s->mip_levels ? s->mip_levels : 1) : 1;
		kind.linear = s->linear;
		kind.swizzled = s->swizzled;
		kind.cube = s->cube;
		kind.volume = s->volume;
		kind.palette = s->palette != NULL;
	}
	else
		kind.format = mask;
	port_vk_back_kind_add(&kind);
}

/* Records a copy back to memory for the notes when another target overlaps the image's memory. */
static void port_vk_back_kind_retired(struct port_vulkan_image const *image, struct port_target const *target)
{
	struct port_vk_back_kind kind;
	port_vk_back_kind_init(&kind, image, PORT_DOWNLOAD_RETIRED);
	kind.offset = target->physical - image->physical;
	kind.width = target->width;
	kind.height = target->height;
	kind.pitch = target->pitch;
	kind.other_depth = target->depth;
	kind.other_swizzled = target->swizzled;
	port_vk_back_kind_add(&kind);
}

static void port_vk_back_kind_add(struct port_vk_back_kind *added)
{
	struct port_vk_back_kind kind = *added;
	int i;
	for (i = 0; i < PORT_VK_BACK_KINDS; i++)
	{
		struct port_vk_back_kind *entry = &port_vk_back_kinds[i];
		if (!entry->count)
		{
			kind.count = 1;
			*entry = kind;
			return;
		}
		kind.count = entry->count;
		if (!memcmp(entry, &kind, sizeof(kind)))
		{
			entry->count++;
			return;
		}
	}
	port_vk_back_kinds_other++;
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

/* whether a filled texture's image still holds what the memory has: the bytes
   are compared with the copy it keeps, once in each of the memory's epochs
   (graphics_target.h's port_memory_epoch), and once more after a busy test of
   that memory, as the game may write there then (port_vulkan_memory_marked) */
static int port_vk_texture_unchanged(struct port_vulkan_texture *texture, struct port_sampler const *s, DWORD levels,
	DWORD runs)
{
	int same;
	if (!texture->kept)
		return 0;
	if (texture->compared_epoch == port_memory_epoch)
	{
		port_vk_compare_count[2]++;
		return 1;
	}
	same = texture->kept_size == port_vk_texture_spans(s, levels, runs, NULL, PORT_VK_SPANS_COUNT) &&
		!port_vk_texture_spans(s, levels, runs, texture->kept, PORT_VK_SPANS_COMPARE);
	port_vk_compare_count[0]++;
	port_vk_memory_compares[PORT_COMPARED_TEXTURES]++;
	port_slow_count(PORT_SLOW_COMPARES, 1);
	port_slow_count(PORT_SLOW_COMPARE_BYTES, (unsigned long)texture->kept_size);
	if (same)
		port_vk_texture_compared(texture);
	else
		port_vk_compare_count[1]++;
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
		DWORD width = level ? s->mips[level].width : s->width, height = level ? s->mips[level].height : s->height;
		DWORD layers = port_vk_level_layers(s, level, faces);
		size_t const face_bytes = (size_t)width * height * texel_size;
		regions[level].bufferOffset = at;
		regions[level].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		regions[level].imageSubresource.mipLevel = level;
		regions[level].imageSubresource.layerCount = layers;
		regions[level].imageExtent.width = width;
		regions[level].imageExtent.height = height;
		regions[level].imageExtent.depth = 1;
		if (port_vk_light && s->volume)
		{
			regions[level].imageSubresource.layerCount = 1;
			regions[level].imageExtent.depth = layers;
		}
		for (face = 0; face < layers; face++, at += face_bytes)
		{
			unsigned char *out = port_vk_texture_staging_bytes + at;
			if (texture->texel_bytes != PORT_VK_FOURS && texture->texel_bytes != 4)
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
   read is the last draw that read the old pixels. If that draw is already
   fully submitted, the upload can run before the current commands (port_vk_ahead).
   Otherwise end the current render pass and record the upload after the earlier reads.
   An upload cannot run inside a pass. Recording uploads ahead keeps each new
   texture in a frame from ending a pass. */
static VkCommandBuffer port_vk_fill_commands(uint64_t read)
{
	if (read < port_vk_draws_given_last)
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
		port_vk_four_counts[0]++;
	else
		port_vk_byte_counts[texel_bytes == 4 ? 0 : 1]++;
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
	port_vk_byte_counts[3]++;
	port_graphics_note("graphics: a texture's channel is not a whole number over its divisor: its image made "
		"of four floats, and its format's since (counted)");
	*need = *need / port_vk_texel_size(texture->texel_bytes) * 16;
	port_vk_texture_destroy(texture);
	if (*need > PORT_VULKAN_STAGING_BYTES || !port_vk_texture_create(texture, s, 16, NULL))
	{
		port_vk_texture_destroy(texture);
		return 0;
	}
	texture->used_at = draw;
	port_vk_byte_counts[1]++;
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
		/* with the staging's part used up, turn the ring */
		if (port_vk_texture_staging_used + upload->need + staging_alignment > PORT_VULKAN_STAGING_BYTES &&
			!port_vk_ring_turn())
			return 0;
		if (!port_vk_begin())
			return 0;
		*offset = PORT_VK_PART * PORT_VULKAN_STAGING_BYTES + ((port_vk_texture_staging_used + mask) & ~mask);
		if (port_vk_texture_to_staging(texture, s, upload->faces, upload->levels, *offset, regions))
			return 1;
		/* A channel is no whole number over its divisor, or scratch space ran out. The exact way
		   takes floats for its format from here on */
		if (s->format < 256)
			port_vk_bytes_refused[s->format] = 1;
		/* (the lighter way takes the nearest bytes then, as a small chip
		   filters no four floats) */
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
static inline __attribute__((always_inline)) int port_vk_record_upload(struct port_vulkan_texture *texture,
	uint64_t read, VkBufferImageCopy const *regions, size_t offset, size_t need)
{
	VkCommandBuffer commands = port_vk_fill_commands(read);
	if (!commands)
		return 0;
	port_vk_texture_layout(commands, texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	if (texture->texel_bytes == 4)
		port_vk_byte_counts[2]++;
	else if (texture->texel_bytes == PORT_VK_FOURS)
		port_vk_four_counts[1]++;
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
	uint64_t const read = texture ? texture->used_at : 0;
	size_t offset;
	if (!texture)
		texture = port_vk_texture_new(s, upload->need, draw, upload->texel_bytes, upload->divisors);
	if (!texture)
		return NULL;
	texture->used_at = draw;
	if (!port_vk_texture_staged(texture, s, draw, upload, &offset, regions) ||
		!port_vk_record_upload(texture, read, regions, offset, upload->need))
		return NULL;
	port_time_enter(PORT_TIME_COMPARE);
	port_vk_texture_keep(texture, s, upload);
	port_time_leave();
	texture->filled = 1;
	port_vk_pixel_count[PORT_VKP_UPLOADS]++;
	return texture;
}

/* Choose the texel encoding and measure both the source span and the staging space. */
static inline __attribute__((always_inline)) void port_vk_measure_texture(struct port_sampler const *s,
	struct port_vk_texture_upload *upload)
{
	DWORD level, texel_size;
	upload->faces = port_vk_texture_layers(s);
	upload->levels = s->mip_levels ? s->mip_levels : 1;
	upload->runs = s->volume ? 1 : upload->faces;
	upload->texel_bytes = port_vk_texture_divisors(s, upload->divisors);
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
   drawing is the color target's physical address. */
static struct port_vulkan_texture *port_vk_texture_of(struct port_sampler const *s, uint64_t draw,
	DWORD drawing)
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
	texture = port_vk_target_texture(s, draw, drawing);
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

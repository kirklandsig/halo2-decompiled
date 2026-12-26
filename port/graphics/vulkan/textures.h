/* port/graphics/vulkan/textures.h: the textures' images: made, compared with the game's memory, found again */

/* the image of a sampler's texture: four floats a texel, six layers for a
   cube map (the faces in the order the software path reads them, +x, -x,
   +y, -y, +z, -z; the view is of six flat layers, and the fragment shader
   chooses the layer and the place on it as the software path chooses the
   face: graphics_lod.h), with every level the sampler found (each half
   the one before, down to one texel at most: Vulkan's rule for an
   image's levels too). A volume has its level 0's slices as
   layers, and each later level fills as many of them as it is deep (the
   shader reads no layer past the level's depth): a layered flat image,
   whose eight texels a read weighs the shader fetches and weighs itself,
   as the software path does */
static uint32_t port_vk_texture_layers(struct port_sampler const *s)
{
	return s->volume ? (s->depth ? s->depth : 1) : s->cube ? 6 : 1;
}

/* texel_bytes 4 an image of bytes, with its channels'
   divisors (port_vk_texture_divisors), 16 one of four floats; PORT_VK_FOURS one of fours, with the divisors */
static int port_vk_texture_create(struct port_vulkan_texture *texture, struct port_sampler const *s,
	DWORD texel_bytes, float const divisors[4])
{
	VkImageCreateInfo image_info;
	VkImageViewCreateInfo view_info;
	VkMemoryRequirements requirements;
	uint32_t faces = port_vk_texture_layers(s);
	uint32_t format = texel_bytes == 4 ? VK_FORMAT_R8G8B8A8_UNORM : texel_bytes == PORT_VK_FOURS ?
		VK_FORMAT_R32G32B32A32_SINT : VK_FORMAT_R32G32B32A32_SFLOAT;
	memset(texture, 0, sizeof(*texture));
	texture->used = 1;
	texture->biased = port_vk_light && texel_bytes == 4 ? s->signs & 15 : 0;
	texture->texel_bytes = texel_bytes == 4 || texel_bytes == PORT_VK_FOURS ? texel_bytes : 16;
	if (texture->texel_bytes != 16)
		memcpy(texture->divisors, divisors, sizeof(texture->divisors));
	texture->bits = s->bits;
	texture->palette = s->palette;
	texture->format = s->format;
	texture->kind = s->kind | (int)(s->signs << 8);
	texture->width = s->width;
	texture->height = s->height;
	texture->pitch = s->pitch;
	texture->size = s->size;
	texture->face_bytes = s->face_bytes;
	texture->levels = s->mip_levels ? s->mip_levels : 1;
	texture->cube = s->cube;
	texture->volume = s->volume;
	texture->depth = s->depth;
	texture->layers = faces;
	texture->swizzled = s->swizzled;
	texture->layout = VK_IMAGE_LAYOUT_UNDEFINED;
	memset(&image_info, 0, sizeof(image_info));
	image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	image_info.imageType = VK_IMAGE_TYPE_2D;
	image_info.format = format;
	image_info.extent.width = s->width;
	image_info.extent.height = s->height;
	image_info.extent.depth = 1;
	image_info.mipLevels = texture->levels;
	image_info.arrayLayers = faces;
	image_info.samples = VK_SAMPLE_COUNT_1_BIT;
	image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
	image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	/* the lighter way's cube maps and volumes are the card's own kinds, for
	   its filter */
	if (port_vk_light && s->volume)
	{
		image_info.imageType = VK_IMAGE_TYPE_3D;
		image_info.extent.depth = faces;
		image_info.arrayLayers = texture->layers = faces = 1;
	}
	else if (port_vk_light && s->cube)
		image_info.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
	/* (one with more layers than the card takes, or larger, is the software
	   path's, which reads the game's memory) */
	if (!port_vk_image_make(&image_info, &texture->image))
	{
		port_graphics_note("graphics: a texture has more layers, or is larger, than the card takes: its draws are the software "
			"path's");
		return 0;
	}
	vkGetImageMemoryRequirements(port_vk_device, texture->image, &requirements);
	if (!port_vk_block_take(texture, &requirements) &&
		(texture->block || !port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &texture->memory) ||
		vkBindImageMemory(port_vk_device, texture->image, texture->memory, 0) != VK_SUCCESS))
		return 0;
	texture->bytes = (size_t)requirements.size;
	port_vk_texture_held(texture);
	memset(&view_info, 0, sizeof(view_info));
	view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	view_info.image = texture->image;
	view_info.viewType = !s->cube && !s->volume ? VK_IMAGE_VIEW_TYPE_2D : !port_vk_light ? VK_IMAGE_VIEW_TYPE_2D_ARRAY :
		s->volume ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_CUBE;
	view_info.format = format;
	view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	view_info.subresourceRange.levelCount = texture->levels;
	view_info.subresourceRange.layerCount = faces;
	return port_vk_create_view(&view_info, &texture->view) == VK_SUCCESS;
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

/* the bytes a texture's image is made from: level 0 of each face (hashed: the faces, or 1 for a
   volume, whose slices are its bytes in one run), then each later level of each face, then the
   palette. op 0 counts them; 1 compares them with kept (1 at the first difference, else 0); 2
   copies them into kept */
static size_t port_vk_texture_spans(struct port_sampler const *s, DWORD levels, DWORD hashed, unsigned char *kept,
	int op)
{
	size_t at = 0;
	DWORD level, face;
	for (level = 0; level < levels; level++)
		for (face = 0; face < hashed; face++)
		{
			unsigned char const *from = s->bits + (size_t)face * s->face_bytes + (level ? s->mips[level].offset : 0);
			size_t size = level ? s->mips[level].size : s->size;
			if (op == 1)
				port_vk_memory_compares[1] += size;
			if (op == 1 && memcmp(kept + at, from, size))
				return 1;
			if (op == 2)
				memcpy(kept + at, from, size);
			at += size;
		}
	if (s->palette)
	{
		if (op == 1)
			port_vk_memory_compares[1] += 256 * sizeof(DWORD);
		if (op == 1 && memcmp(kept + at, s->palette, 256 * sizeof(DWORD)))
			return 1;
		if (op == 2)
			memcpy(kept + at, s->palette, 256 * sizeof(DWORD));
		at += 256 * sizeof(DWORD);
	}
	return op == 1 ? 0 : at;
}

/* a texture's kept copy found the memory's bytes in this epoch: its epoch, and its pages' bits */
static void port_vk_texture_compared(struct port_vulkan_texture *texture)
{
	texture->compared_epoch = port_memory_epoch;
	port_vk_pages_compared(texture->kept_low, (size_t)(texture->kept_high - texture->kept_low));
	if (texture->palette)
		port_vk_pages_compared(texture->palette, 256 * sizeof(DWORD));
}

/* a texture just filled keeps a copy of its bytes for the next draw's compare; with no room for one
   it is filled again at its next draw */
static void port_vk_texture_keep(struct port_vulkan_texture *texture, struct port_sampler const *s, DWORD levels,
	DWORD hashed)
{
	size_t total = port_vk_texture_spans(s, levels, hashed, NULL, 0);
	/* the memory port_vk_texture_spans takes them from (level 0
	   of each face, then each later level of each face) */
	size_t end = s->size + (size_t)(hashed ? hashed - 1 : 0) * s->face_bytes;
	DWORD level;
	for (level = 1; level < levels; level++)
	{
		size_t last = (size_t)(hashed ? hashed - 1 : 0) * s->face_bytes + s->mips[level].offset + s->mips[level].size;
		if (last > end)
			end = last;
	}
	texture->kept_low = s->bits;
	texture->kept_high = s->bits + end;
	if (!texture->kept || texture->kept_size != total)
	{
		free(texture->kept);
		texture->kept = malloc(total ? total : 1);
		texture->kept_size = texture->kept ? total : 0;
	}
	if (texture->kept)
		port_vk_texture_spans(s, levels, hashed, texture->kept, 2);
	/* the copy is the memory's bytes in this epoch */
	port_vk_texture_compared(texture);
}

/* the copies back to the memory that a texture read of a render target's memory and a clear of some
   channels asked for, by kind, for the notes (port_vulkan_back_kinds_text): the first eight kinds
   seen, each with its count, and the copies of any later kind together */
struct port_vk_back_kind
{
	int what;                            /* PORT_DOWNLOAD_TEXTURE or PORT_DOWNLOAD_CLEAR */
	DWORD target_width, target_height, target_pitch;
	int target_depth, target_swizzled;
	/* a texture read: the texture's place within the target's memory and
	   its shape; a clear: the channels' mask in format */
	DWORD offset, format, width, height, pitch, levels;
	int linear, swizzled, cube, volume, palette;
	/* an image parked or retired with its pixels newer for another target
	   over its memory: that target's place (offset, from the image's
	   start), shape (width, height, pitch) and kind */
	int other_depth, other_swizzled;
	unsigned long count;
};
#define PORT_VK_BACK_KINDS 8
static struct port_vk_back_kind port_vk_back_kinds[PORT_VK_BACK_KINDS];
static unsigned long port_vk_back_kinds_other;

static void port_vk_back_kind_add(struct port_vk_back_kind *added);

static void port_vk_back_kind_count(int what, struct port_vulkan_image const *held, struct port_sampler const *s,
	DWORD mask)
{
	struct port_vk_back_kind kind;
	memset(&kind, 0, sizeof(kind));
	kind.what = what;
	kind.target_width = held->width;
	kind.target_height = held->height;
	kind.target_pitch = held->pitch;
	kind.target_depth = held->depth;
	kind.target_swizzled = held->swizzled;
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

/* an image parked or retired with its pixels newer, for another target
   over its memory: its pixels come to the memory (a copy back) */
static void port_vk_back_kind_retired(struct port_vulkan_image const *image, struct port_target const *target)
{
	struct port_vk_back_kind kind;
	memset(&kind, 0, sizeof(kind));
	kind.what = PORT_DOWNLOAD_RETIRED;
	kind.target_width = image->width;
	kind.target_height = image->height;
	kind.target_pitch = image->pitch;
	kind.target_depth = image->depth;
	kind.target_swizzled = image->swizzled;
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

/* An entry of the texture table is looked for at every stage of every draw,
   so a hint is looked at first: one of PORT_VK_TEXTURE_HINTS slots by the
   texture's address, which names the entry the last search found. A texture
   the game reads (not a target's image, not a snapshot) has one entry at most
   for its key: an entry is made only after the search found none, and its key
   stays until the entry is destroyed. So the entry the hint names, where it
   is used and has the key, is the one the search finds */
#define PORT_VK_TEXTURE_HINTS 2048
static unsigned short port_vk_texture_hints[PORT_VK_TEXTURE_HINTS];   /* an entry's index plus 1; 0 none */

/* the search's test of an entry: a used texture the game reads, of the
   sampler's key */
static inline int port_vk_texture_has_key(struct port_vulkan_texture const *entry, struct port_sampler const *s,
	DWORD levels, DWORD texel_bytes)
{
	return entry->used && !entry->target && !entry->snapshot && entry->bits == s->bits && entry->palette == s->palette &&
		entry->format == s->format && entry->kind == (s->kind | (int)(s->signs << 8)) &&
		entry->width == s->width && entry->height == s->height && entry->pitch == s->pitch &&
		entry->size == s->size && entry->cube == s->cube && entry->face_bytes == s->face_bytes &&
		entry->swizzled == s->swizzled && entry->levels == levels && entry->volume == s->volume &&
		entry->depth == s->depth && entry->texel_bytes == texel_bytes;
}

/* the texture's entry; NULL for none */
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

/* whether a filled texture's image still holds what the memory has. The
   bytes are compared with the copy it keeps, once in each of the memory's
   epochs (graphics_target.h's port_memory_epoch): within one the game changes no
   texture */
static int port_vk_texture_unchanged(struct port_vulkan_texture *texture, struct port_sampler const *s, DWORD levels,
	DWORD hashed)
{
	int same;
	if (!texture->kept)
		return 0;
	if (texture->compared_epoch == port_memory_epoch)
	{
		port_vk_compare_count[2]++;
		return 1;
	}
	same = texture->kept_size == port_vk_texture_spans(s, levels, hashed, NULL, 0) &&
		!port_vk_texture_spans(s, levels, hashed, texture->kept, 1);
	port_vk_compare_count[0]++;
	port_vk_memory_compares[0]++;
	port_slow_count(PORT_SLOW_COMPARES, 1);
	port_slow_count(PORT_SLOW_COMPARE_BYTES, (unsigned long)texture->kept_size);
	if (same)
		port_vk_texture_compared(texture);
	else
		port_vk_compare_count[1]++;
	return same;
}

/* a texture's levels into the staging ring from its byte AT on: each level
   after the one before, here and in the image, its faces one after the other
   (a volume's slices). REGIONS says what goes where. 0 where a channel of an
   image of bytes is no whole number over its divisor */
static int port_vk_texture_to_staging(struct port_vulkan_texture const *texture, struct port_sampler const *s,
	DWORD faces, DWORD levels, size_t at, VkBufferImageCopy regions[PORT_SAMPLER_LEVELS])
{
	size_t const texel_size = port_vk_texel_size(texture->texel_bytes);
	DWORD face, level;
	memset(regions, 0, PORT_SAMPLER_LEVELS * sizeof(regions[0]));
	for (level = 0; level < levels && level < PORT_SAMPLER_LEVELS; level++)
	{
		DWORD width = level ? s->mips[level].width : s->width, height = level ? s->mips[level].height : s->height;
		DWORD layers = level && s->volume ? (s->mips[level].depth ? s->mips[level].depth : 1) : faces;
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

/* the commands to fill a texture in; NULL when there are none. A fill cannot
   be made inside a pass, and a frame that many textures come in would end and
   begin its pass at each. So it goes ahead of all that is recorded, unless
   that may read the texture as it was: read is the last draw that did
   (port_vk_texture_settle) */
static VkCommandBuffer port_vk_fill_commands(uint64_t read)
{
	if (read < port_vk_draws_given_last)
		return port_vk_ahead();
	port_vk_close_pass();
	return port_vk_commands;
}

/* the texture made where there is none yet (TEXTURE NULL), and filled from
   the memory; NULL when the backend cannot take it. need: its texels' bytes.
   draw: this draw's number (a texture it reads is not let go for another of
   its stages) */
static struct port_vulkan_texture *port_vk_texture_filled(struct port_sampler const *s,
	struct port_vulkan_texture *texture, size_t need, uint64_t draw, DWORD hashed, DWORD faces, DWORD levels,
	DWORD texel_bytes, float const divisors[4])
{
	VkBufferImageCopy regions[PORT_SAMPLER_LEVELS];
	uint64_t const read = texture ? texture->used_at : 0;
	int rounded = port_vk_rounds(s);
	VkCommandBuffer commands;
	size_t offset;
	if (!texture)
	{
		/* room: the textures unread for longest go first */
		texture = port_vk_texture_room(need, draw);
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
	}
	texture->used_at = draw;
	for (;;)
	{
		/* the staging's part is used up: the other part */
		if (port_vk_texture_staging_used + need + 16 > PORT_VULKAN_STAGING_BYTES && !port_vk_ring_turn())
			return NULL;
		if (!port_vk_begin())
			return NULL;
		offset = PORT_VK_PART * PORT_VULKAN_STAGING_BYTES + ((port_vk_texture_staging_used + 15) & ~(size_t)15);
		if (port_vk_texture_to_staging(texture, s, faces, levels, offset, regions))
			break;
		/* a channel that is no whole number over its divisor: the texture is
		   made again of four floats in its place, and its format never of
		   bytes again (nothing was recorded for it yet) */
		port_vk_byte_counts[3]++;
		if (s->format < 256)
			port_vk_bytes_refused[s->format] = 1;
		/* (the lighter way takes the nearest bytes then, as a small chip
		   filters no four floats) */
		if (port_vk_light && !rounded)
		{
			rounded = 1;
			texture->divisors[0] = texture->divisors[1] = texture->divisors[2] = texture->divisors[3] = 255.0f;
			continue;
		}
		port_graphics_note("graphics: a texture's channel is not a whole number over its divisor: its image made "
			"of four floats, and its format's since (counted)");
		need = need / port_vk_texel_size(texture->texel_bytes) * 16;
		port_vk_texture_destroy(texture);
		if (need > PORT_VULKAN_STAGING_BYTES || !port_vk_texture_create(texture, s, 16, NULL))
		{
			port_vk_texture_destroy(texture);
			return NULL;
		}
		texture->used_at = draw;
		port_vk_byte_counts[1]++;
	}
	commands = port_vk_fill_commands(read);
	if (!commands)
		return NULL;
	port_vk_texture_layout(commands, texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	if (texture->texel_bytes == 4)
		port_vk_byte_counts[2]++;
	else if (texture->texel_bytes == PORT_VK_FOURS)
		port_vk_four_counts[1]++;
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBufferToImage(commands, port_vk_texture_staging, texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		levels, regions);
	port_vk_texture_layout(commands, texture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	port_vk_texture_staging_used = offset - PORT_VK_PART * PORT_VULKAN_STAGING_BYTES + need;
	/* the copy for the next draw's compare */
	port_time_enter(PORT_TIME_HASH);
	port_vk_texture_keep(texture, s, levels, hashed);
	port_time_leave();
	texture->filled = 1;
	port_vk_pixel_count[PORT_VKP_UPLOADS]++;
	return texture;
}

/* the texture a stage reads, its image holding what the memory holds now;
   NULL when the backend cannot take it */
static struct port_vulkan_texture *port_vk_texture_of(struct port_sampler const *s, uint64_t draw,
	DWORD drawing)
{
	/* a volume's layers: its slices, as many at each level as it is deep;
	   its bytes are taken whole (one face of every slice) */
	DWORD faces = port_vk_texture_layers(s), levels = s->mip_levels ? s->mip_levels : 1, level;
	DWORD hashed = s->volume ? 1 : faces, texel_bytes;
	size_t need, span;
	float divisors[4] = {255.0f, 255.0f, 255.0f, 255.0f};
	struct port_vulkan_texture *texture;
	struct port_sampler raw;
	int same;
	if (!s->on || !s->bits || !s->width || !s->height)
		return NULL;
	/* the texture's bytes with every queued software draw in
	   them (a render target read as a texture) */
	port_raster_wait(PORT_STEP_BACKEND);
	/* a depth texture read through the shadow compare: its image holds each
	   texel's depth itself (PORT_SHADOW_RAW), which the shaders compare before
	   the filter weighs the texels (graphics_shader_texture.c's
	   port_shader_sample_shadow) */
	if (s->format == PORT_SHADOW_FORMAT)
	{
		memcpy(&raw, s, sizeof(raw));
		raw.shadow_function = PORT_SHADOW_RAW;
		s = &raw;
	}
	/* a render target read from its own image, also under a colour sign (the
	   shader has it: the key's signs) */
	texture = port_vk_target_texture(s, draw, drawing);
	if (texture)
		return texture;
	texel_bytes = port_vk_texture_divisors(s, divisors);
	need = (size_t)s->width * s->height * port_vk_texel_size(texel_bytes) * faces;
	span = s->size;
	for (level = 1; level < levels; level++)
	{
		need += (size_t)s->mips[level].width * s->mips[level].height * port_vk_texel_size(texel_bytes) *
			(s->volume ? (s->mips[level].depth ? s->mips[level].depth : 1) : faces);
		if (s->mips[level].offset + s->mips[level].size > span)
			span = s->mips[level].offset + s->mips[level].size;
	}
	span += (size_t)(hashed - 1) * s->face_bytes;
	if (need > PORT_VULKAN_STAGING_BYTES)
		return NULL;
	/* any other texture within a render target's memory: what the image
	   holds, and what is carried there, comes to the memory first (a read:
	   the image stays as new) */
	if (!port_vk_images_to_memory(s->physical, (DWORD)span, PORT_DOWNLOAD_TEXTURE, 0, s) ||
		!port_vk_carry_access(s->physical, (DWORD)span))
		return NULL;
	texture = port_vk_texture_find(s, levels, texel_bytes);
	port_time_enter(PORT_TIME_HASH);
	same = texture && texture->filled && port_vk_texture_unchanged(texture, s, levels, hashed);
	port_time_leave();
	if (same)
	{
		texture->used_at = draw;
		return texture;
	}
	/* a texture's making and filling: the textures' time
	   (graphics_time.c; a wait for room is the wait's) */
	port_slow_count(texture ? PORT_SLOW_TEXTURES_AGAIN : PORT_SLOW_TEXTURES, 1);
	port_slow_count(PORT_SLOW_TEXTURE_BYTES, (unsigned long)need);
	port_time_enter(PORT_TIME_TEXTURE);
	texture = port_vk_texture_filled(s, texture, need, draw, hashed, faces, levels, texel_bytes, divisors);
	port_time_leave();
	return texture;
}

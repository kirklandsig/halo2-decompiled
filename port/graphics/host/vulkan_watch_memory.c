/* port/graphics/host/vulkan_watch_memory.c: images, buffers, and the memory they lie in. */

#include "vulkan_watch.h"

/* ---- memory, images, buffers ---- */
EXPORT VkResult vkCreateImage(VkDevice d, const VkImageCreateInfo *i, const void *a, VkImage *h)
{
	VkResult r;
	struct object *o;
	uint32_t side = i->extent.width > i->extent.height ? i->extent.width : i->extent.height, chain = 1;
	FAIL_IF_ASKED(vkCreateImage);
	if ((option_least || card_played) && (side > own_limits.maxImageDimension2D ||
		i->arrayLayers > own_limits.maxImageArrayLayers ||
		i->samples != 1))
		report("an image past this card's limits");
	{
		/* what the card says its format can be used for */
		VkFlags const uses = format_uses(i->format, i->tiling == 1);
		if (!uses)
		{
			report("an image of a format this card has not (%u)", i->format);
			if (card_played)
				return -11;                  /* VK_ERROR_FORMAT_NOT_SUPPORTED, as its driver may say */
		}
		else if (((i->usage & 0x4) && !(uses & 0x1)) || ((i->usage & 0x8) && !(uses & 0x2)) ||
			((i->usage & 0x10) && !(uses & 0x80)) || ((i->usage & 0x20) && !(uses & 0x200)) ||
			((i->usage & 0x80) && !(uses & 0x280)))
			report("an image for a use its format has not on this card (format %u, uses %x)", i->format, i->usage);
		if (!i->usage)
			report("an image for no use");
		if (i->initialLayout != 0 && i->initialLayout != 8)
			report("a new image in a layout of its own");
	}
	r = real_vkCreateImage(d, i, a, h);
	if (r)
		return r;
	pthread_mutex_lock(&watch_lock);
	o = object_make(IMAGE, *h);
	o->layout = i->initialLayout;
	o->format = i->format;
	o->width = i->extent.width;
	o->height = i->extent.height;
	o->levels = i->mipLevels;
	o->layers = i->arrayLayers;
	o->usage = i->usage;
	o->flags = i->flags;
	o->linear = i->tiling == 1;
	o->depth = i->format == 129 || i->format == 130;
	while (side >> chain)
		chain++;
	if (i->mipLevels > chain)
		report("an image of more levels than its size has");
	if (side > 4096)
		report("an image over 4096 a side (the least a card promises)");
	if (option_layers && i->arrayLayers > option_layers)
		report("an image of more layers than the device takes");
	if (i->arrayLayers > 256)
		report("an image of over 256 layers (the least a card promises)");
	if ((i->flags & 0x10) && (i->extent.width != i->extent.height || i->arrayLayers < 6))
		report("a cube image that is not square or has fewer than six layers");
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkDestroyImage(VkDevice d, VkImage i, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(IMAGE, i);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyImage(d, i, a);
}

EXPORT void vkGetImageMemoryRequirements(VkDevice d, VkImage i, VkMemoryRequirements *m)
{
	struct object *o;
	real_vkGetImageMemoryRequirements(d, i, m);
	if (memory_kind_count)
		m->memoryTypeBits = image_kinds;
	pthread_mutex_lock(&watch_lock);
	if ((o = object_find(IMAGE, i)))
	{
		o->kinds_allowed = m->memoryTypeBits;
		o->alignment = m->alignment;
		o->needed = m->size;
	}
	pthread_mutex_unlock(&watch_lock);
}

/* an image or a buffer is put into a piece of memory: 1 when the piece is
   there; the requirements asked for it must allow the place */
static int object_place(struct object *o, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *k = object_find(MEMORY, m);
	char const *const what = kind_names[o->kind];
	if (!k)
	{
		report("%s %s put into memory that is gone", A_KIND(o->kind), what);
		return 0;
	}
	if (o->memory)
		report("%s %s put into memory twice", A_KIND(o->kind), what);
	o->memory = m;
	o->memory_serial = k->serial;
	o->bound_at = at;
	if (o->kinds_allowed && !(o->kinds_allowed & 1u << k->memory_kind))
		report("%s %s in a kind of memory its requirements do not allow", A_KIND(o->kind), what);
	if (o->alignment && at % o->alignment)
		report("%s %s at a place in its memory that its alignment does not allow", A_KIND(o->kind), what);
	if (o->needed && at + o->needed > k->size)
		report("%s %s that does not fit in its memory", A_KIND(o->kind), what);
	if (!o->needed)
		report("%s %s put into memory before its requirements were asked", A_KIND(o->kind), what);
	/* (two images in one piece keep clear of each other; no image and buffer
	   share one) */
	if (o->kind == IMAGE && k->bound_images)
	{
		struct object *other;
		for (other = objects_followed; other; other = other->next_followed)
			if (other != o && other->kind == IMAGE && other->memory == m && other->memory_serial == k->serial &&
				at < other->bound_at + other->needed && other->bound_at < at + o->needed)
			{
				report("an image over another one in the same memory");
				break;
			}
	}
	if (o->kind == IMAGE ? k->bound_buffers : k->bound_images)
		if (own_limits.bufferImageGranularity > 1)
			report("an image and a buffer in one piece of memory, on a card that wants them %lu bytes apart",
				(unsigned long)own_limits.bufferImageGranularity);
	if (o->kind == IMAGE)
		k->bound_images++;
	else
		k->bound_buffers++;
	return 1;
}

EXPORT VkResult vkBindImageMemory(VkDevice d, VkImage i, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *o;
	FAIL_IF_ASKED(vkBindImageMemory);
	pthread_mutex_lock(&watch_lock);
	if (!(o = object_find(IMAGE, i)) || !object_place(o, m, at))
	{
		if (!o)
			report("an image put into memory that is gone itself");
		pthread_mutex_unlock(&watch_lock);
		return -3;
	}
	if ((o = object_find(MEMORY, m)) && o->hollow)
		report("an image in memory that has no addresses");
	pthread_mutex_unlock(&watch_lock);
	return real_vkBindImageMemory(d, i, m, at);
}

EXPORT VkResult vkCreateImageView(VkDevice d, const VkImageViewCreateInfo *i, const void *a, VkImageView *v)
{
	VkResult r;
	struct object *o, *image;
	FAIL_IF_ASKED(vkCreateImageView);
	pthread_mutex_lock(&watch_lock);
	image = object_find(IMAGE, i->image);
	if (!image)
		report("a view made of an image that is gone");
	else
		check_in_memory(image);
	if (option_one_lock && submission_finished < submission_recorded - 1)
		report("a view made while the driver draws: the thread stands until that is done, and nobody answers for the window");
	pthread_mutex_unlock(&watch_lock);
	if (!image)
		return -3;
	r = real_vkCreateImageView(d, i, a, v);
	if (r)
		return r;
	pthread_mutex_lock(&watch_lock);
	o = object_make(VIEW, *v);
	o->of = i->image;
	image = object_find(IMAGE, i->image);
	if (image)
	{
		o->of_serial = image->serial;
		if (i->viewType == 6)
			check_feature(F_CUBE_ARRAY, "a view of cube maps in rows");
		if ((i->viewType == 3 || i->viewType == 6) && !(image->flags & 0x10))
			report("a cube view of an image that was not made for one");
		if (i->subresourceRange.baseMipLevel + i->subresourceRange.levelCount > image->levels ||
			i->subresourceRange.baseArrayLayer + i->subresourceRange.layerCount > image->layers)
			report("a view past its image's levels or layers");
		if (i->format != image->format)
			report("a view of another format than its image's");
		if ((image->usage & 0x84) && image->depth && (i->subresourceRange.aspectMask & 6) == 6 &&
			!(image->usage & 0x20))
			report("a view of both parts of a depth image to read");
	}
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkDestroyImageView(VkDevice d, VkImageView v, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(VIEW, v);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyImageView(d, v, a);
}

EXPORT VkResult vkCreateBuffer(VkDevice d, const VkBufferCreateInfo *i, const void *a, VkBuffer *b)
{
	VkResult r;
	struct object *o;
	FAIL_IF_ASKED(vkCreateBuffer);
	r = real_vkCreateBuffer(d, i, a, b);
	if (r)
		return r;
	pthread_mutex_lock(&watch_lock);
	o = object_make(BUFFER, *b);
	o->size = i->size;
	o->usage = i->usage;
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkDestroyBuffer(VkDevice d, VkBuffer b, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(BUFFER, b);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyBuffer(d, b, a);
}

EXPORT void vkGetBufferMemoryRequirements(VkDevice d, VkBuffer b, VkMemoryRequirements *m)
{
	struct object *o;
	real_vkGetBufferMemoryRequirements(d, b, m);
	if (memory_kind_count)
		m->memoryTypeBits = buffer_kinds;
	pthread_mutex_lock(&watch_lock);
	if ((o = object_find(BUFFER, b)))
	{
		o->kinds_allowed = m->memoryTypeBits;
		o->alignment = m->alignment;
		o->needed = m->size;
	}
	pthread_mutex_unlock(&watch_lock);
}

EXPORT VkResult vkBindBufferMemory(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *o, *k;
	FAIL_IF_ASKED(vkBindBufferMemory);
	pthread_mutex_lock(&watch_lock);
	o = object_find(BUFFER, b);
	k = object_find(MEMORY, m);
	if (!o || !object_place(o, m, at))
	{
		if (!o)
			report("a buffer put into memory that is gone itself");
		pthread_mutex_unlock(&watch_lock);
		return -3;
	}
	if (o && k)
	{
		VkFlags const kind = kind_flags(k->memory_kind);
		if (k->hollow)
			report("a buffer in memory that has no addresses");
		/* (the card's own memory that the processor writes) */
		if (memory_kind_count && (kind & 3) == 3)
			seen_buffers++;
		if (o->usage & 2)
			k->copied_into = o->usage;
	}
	pthread_mutex_unlock(&watch_lock);
	return real_vkBindBufferMemory(d, b, m, at);
}

EXPORT VkResult vkAllocateMemory(VkDevice d, const VkMemoryAllocateInfo *i, const void *a, VkDeviceMemory *m)
{
	VkMemoryAllocateInfo info = *i;
	VkResult r;
	struct object *o;
	double mb = (double)i->allocationSize / 1048576.0;
	int hollow = 0;
	/* the card's own memory that the processor does not see counts against
	   WATCH_MB; a heap with room of its own (the window of the card's memory
	   that the processor writes) against that */
	uint32_t const kind = i->memoryTypeIndex;
	uint32_t const heap = memory_kind_count && kind < memory_kind_count ? memory_kinds[kind].heap : 0;
	int const own = !memory_kind_count || (kind < memory_kind_count && memory_kinds[kind].flags == 1);
	FAIL_IF_ASKED(vkAllocateMemory);
	if (memory_kind_count && kind >= memory_kind_count)
	{
		report("memory asked of a kind the card has not");
		return -2;
	}
	if ((option_memory_mb && own && megabytes_live + mb > option_memory_mb) ||
		(!own && heap_mb[heap] && heap_live[heap] + mb > heap_mb[heap]))
	{
		calls_failed++;
		if (!option_hollow)
			return -2;
		hollow = 1;
	}
	if (memory_kind_count)
		info.memoryTypeIndex = 0;
	r = real_vkAllocateMemory(d, &info, a, m);
	if (r)
		return r;
	if (option_fill)
	{
		void *bytes;
		if (!hollow && !real_vkMapMemory(d, *m, 0, info.allocationSize, 0, &bytes))
		{
			uint32_t *w = bytes;
			size_t n = info.allocationSize / 4, k;
			for (k = 0; k < n; k++)
				w[k] = (uint32_t)k * 2654435761u ^ 0x5a5a5a5au;
			real_vkUnmapMemory(d, *m);
		}
	}
	pthread_mutex_lock(&watch_lock);
	o = object_make(MEMORY, *m);
	o->memory_kind = i->memoryTypeIndex;
	o->size = i->allocationSize;
	o->hollow = hollow;
	o->mb = !hollow && own ? mb : 0;
	if (!own && heap_mb[heap])
	{
		heap_live[heap] += mb;
		o->heap_counted = (int)heap + 1;
	}
	megabytes_live += o->mb;
	if (megabytes_live > megabytes_most)
		megabytes_most = megabytes_live;
	allocations_made++;
	if (++allocations_live > allocations_most)
	{
		allocations_most = allocations_live;
		if (allocations_live == 4097)
			report("over 4096 allocations at once (the least a card promises)");
	}
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkFreeMemory(VkDevice d, VkDeviceMemory m, const void *a)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = object_find(MEMORY, m);
	if (o)
	{
		allocations_live--;
		megabytes_live -= o->mb;
		if (o->heap_counted)
			heap_live[o->heap_counted - 1] -= (double)o->size / 1048576.0;
		if (o->card_wrote)
			report("memory that is not coherent let go after the card wrote it, and the processor never asked to see what "
				"was written");
		free(o->own);
		o->own = NULL;
	}
	object_drop(MEMORY, m);
	pthread_mutex_unlock(&watch_lock);
	real_vkFreeMemory(d, m, a);
}

static int memory_read_quickly(void)
{
	uint32_t k;
	for (k = 0; k < memory_kind_count && (memory_kinds[k].flags & 0xe) != 0xe; k++)
		;
	return k < memory_kind_count;
}

EXPORT VkResult vkMapMemory(VkDevice d, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n, VkFlags f, void **p)
{
	struct object *o;
	FAIL_IF_ASKED(vkMapMemory);
	pthread_mutex_lock(&watch_lock);
	o = object_find(MEMORY, m);
	if (!o)
		report("memory mapped that is gone");
	else if (memory_kind_count && !(kind_flags(o->memory_kind) & 2))
		report("memory the processor cannot see is mapped");
	else
	{
		if (o->mapped)
			report("memory mapped that is mapped already");
		if (at >= o->size || (n != ~(VkDeviceSize)0 && at + n > o->size))
			report("memory mapped past its end");
		o->mapped = 1;
		o->mapped_end = n == ~(VkDeviceSize)0 ? o->size : at + n;
		/* (where the card has a kind both sides may use that the processor
		   reads quickly) */
		if (memory_kind_count && o->copied_into && !(kind_flags(o->memory_kind) & 8) && memory_read_quickly())
			report("a buffer copies go into (usage %x) in memory the processor reads uncached", o->copied_into);
	}
	pthread_mutex_unlock(&watch_lock);
	if (!o || (memory_kind_count && !(kind_flags(o->memory_kind) & 2)))
		return -5;
	if (o->hollow)
	{
		*p = (void *)(uintptr_t)-1;
		return 0;
	}
	return real_vkMapMemory(d, m, at, n, f, p);
}

EXPORT void vkUnmapMemory(VkDevice d, VkDeviceMemory m)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = object_find(MEMORY, m);
	if (!o)
		report("memory unmapped that is gone");
	else if (!o->mapped)
		report("memory unmapped that is not mapped");
	if (o)
		o->mapped = 0;
	pthread_mutex_unlock(&watch_lock);
	if (o && !o->hollow)
		real_vkUnmapMemory(d, m);
}

/* what the processor wrote into memory that is not coherent is the card's to
   read from here on, and what the card wrote the processor's (WATCH_STALE) */
static VkResult check_ranges(VkDevice d, uint32_t n, const mapped_range *r, int flush)
{
	uint32_t k;
	pthread_mutex_lock(&watch_lock);
	for (k = 0; k < n; k++)
	{
		struct object *o = object_find(MEMORY, r[k].memory);
		if (!o || !o->mapped)
		{
			report("memory %s that is %s", flush ? "flushed" : "asked to be seen", o ? "not mapped" : "gone");
			pthread_mutex_unlock(&watch_lock);
			return -3;
		}
		/* a card takes such memory in pieces of its own size, 256 bytes at
		   the most: a range begins at a multiple of it and is one long, or
		   ends where the piece of memory does */
		if (r[k].offset % 256 || (r[k].size != ~0ull && r[k].size % 256 && r[k].offset + r[k].size != o->size))
			report("memory %s from a place or for a size that is no multiple of 256 bytes (what a card may ask)",
				flush ? "flushed" : "asked to be seen");
		if (r[k].size == ~0ull && o->mapped_end % 256 && o->mapped_end != o->size)
			report("memory %s to its end, which is not mapped and no multiple of 256 bytes (what a card may ask)",
				flush ? "flushed" : "asked to be seen");
		if (flush)
			o->flushed = submission_recorded;
		else
			o->card_wrote = 0;
	}
	pthread_mutex_unlock(&watch_lock);
	return flush ? (real_flush ? real_flush(d, n, r) : 0) : (real_invalidate ? real_invalidate(d, n, r) : 0);
}

EXPORT VkResult vkFlushMappedMemoryRanges(VkDevice d, uint32_t n,
	const mapped_range *r) { return check_ranges(d, n, r, 1); }

EXPORT VkResult vkInvalidateMappedMemoryRanges(VkDevice d, uint32_t n,
	const mapped_range *r) { return check_ranges(d, n, r, 0); }

void own_image_size(VkDevice d, VkImage i, VkMemoryRequirements *m)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = object_find(IMAGE, i);
	m->alignment = 256;
	m->size = o ? ((VkDeviceSize)o->width * o->height * o->layers * 16 * (o->levels > 1 ? 2 : 1) +
		255) & ~(VkDeviceSize)255 : 256;
	pthread_mutex_unlock(&watch_lock);
}

VkResult own_bytes(VkDevice d, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n, VkFlags f, void **p)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = object_find(MEMORY, m);
	if (o && !o->own)
		o->own = calloc(1, (size_t)o->size);
	*p = o && o->own ? (char *)o->own + at : NULL;
	pthread_mutex_unlock(&watch_lock);
	return *p ? 0 : VK_ERROR_OUT_OF_HOST_MEMORY;
}

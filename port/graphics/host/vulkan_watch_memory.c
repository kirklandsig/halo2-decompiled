/* port/graphics/host/vulkan_watch_memory.c tracks images, their views, buffers and the memory they occupy
   for the Vulkan watch. It checks their uses and the ranges the processor maps, flushes or invalidates.
   Start at object_place to see how the watch checks and records both image and buffer bindings.
   vkAllocateMemory applies the simulated memory limits. check_ranges records flushes and
   invalidations for each allocation. */

#include "vulkan_watch.h"

/* Vulkan values that vulkan_api.h does not name. The first line holds VK_IMAGE_USAGE_STORAGE_BIT,
   VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT, VK_IMAGE_TILING_LINEAR and VK_IMAGE_VIEW_TYPE_CUBE_ARRAY.
   The other two are errors. */
enum
{
	USED_AS_STORAGE = 0x8, STORAGE_FORMAT = 0x2, TILING_LINEAR = 1, VIEW_OF_CUBES = 6,
	NO_SUCH_FORMAT = -11,                /* VK_ERROR_FORMAT_NOT_SUPPORTED */
	NOT_MAPPED = -5                     /* VK_ERROR_MEMORY_MAP_FAILED */
};
/* The watch uses this alignment in bytes for both flushes and invalidations. */
enum { FLUSHED_AT_ONCE = 256 };

/* ---- images ---- */

/* Checks the simulated size and sample limits with WATCH_LEAST or WATCH_CARD. Records the image on success. */
EXPORT VkResult vkCreateImage(VkDevice d, const VkImageCreateInfo *i, const void *a, VkImage *h)
{
	VkResult r;
	struct object *o;
	uint32_t const side = i->extent.width > i->extent.height ? i->extent.width : i->extent.height;
	uint32_t longest, chain = 1;
	FAIL_IF_ASKED(vkCreateImage);
	if ((option_least || card_played) && (side > own_limits.maxImageDimension2D ||
		i->arrayLayers > own_limits.maxImageArrayLayers || i->samples != VK_SAMPLE_COUNT_1_BIT))
		report("an image past this card's limits");
	{
		/* what the card says its format can be used for */
		VkFlags const uses = format_uses(i->format, i->tiling == TILING_LINEAR);
		if (!uses)
		{
			report("an image of a format this card has not (%u)", i->format);
			if (card_played)
				return NO_SUCH_FORMAT;           /* (as its driver may say) */
		}
		else if (((i->usage & VK_IMAGE_USAGE_SAMPLED_BIT) && !(uses & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) ||
			((i->usage & USED_AS_STORAGE) && !(uses & STORAGE_FORMAT)) ||
			((i->usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) && !(uses & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT)) ||
			((i->usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) &&
				!(uses & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)) ||
			((i->usage & VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT) &&
				!(uses & (VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT))))
			report("an image for a use its format has not on this card (format %u, uses %x)", i->format, i->usage);
		if (!i->usage)
			report("an image for no use");
		if (i->initialLayout != VK_IMAGE_LAYOUT_UNDEFINED && i->initialLayout != LAYOUT_PREINITIALIZED)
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
	o->slices = i->extent.depth;
	o->levels = i->mipLevels;
	o->layers = i->arrayLayers;
	o->usage = i->usage;
	o->flags = i->flags;
	o->linear = i->tiling == TILING_LINEAR;
	o->depth = i->format == VK_FORMAT_D24_UNORM_S8_UINT || i->format == VK_FORMAT_D32_SFLOAT_S8_UINT;
	/* The slice count halves at each mip level until it reaches one. Array layers stay the same. */
	for (longest = side > o->slices ? side : o->slices; longest > 1; longest >>= 1)
		chain++;
	if (i->mipLevels > chain)
		report("an image of more levels than its size has");
	if (side > LEAST_IMAGE_SIDE)
		report("an image over 4096 a side (the least a card promises)");
	if (option_layers && i->arrayLayers > option_layers)
		report("an image of more layers than the device takes");
	if (i->arrayLayers > LEAST_IMAGE_LAYERS)
		report("an image of over 256 layers (the least a card promises)");
	if ((i->flags & VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT) && (i->extent.width != i->extent.height || i->arrayLayers < 6))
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

/* Apply the simulated type mask, if any, and save the requirements for the binding checks. */
static void record_requirements(int kind, uint64_t handle, uint32_t kinds, VkMemoryRequirements *m)
{
	struct object *o;
	if (memory_kind_count)
		m->memoryTypeBits = kinds;
	pthread_mutex_lock(&watch_lock);
	if ((o = object_find(kind, handle)))
	{
		o->kinds_allowed = m->memoryTypeBits;
		o->alignment = m->alignment;
		o->needed = m->size;
	}
	pthread_mutex_unlock(&watch_lock);
}

EXPORT void vkGetImageMemoryRequirements(VkDevice d, VkImage i, VkMemoryRequirements *m)
{
	real_vkGetImageMemoryRequirements(d, i, m);
	record_requirements(IMAGE, i, image_kinds, m);
}

/* Record an image or buffer binding at byte offset AT. Return the allocation, or NULL if it is gone.
   Report other violations and let the driver handle the call. */
static struct object *object_place(struct object *o, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *k = object_find(MEMORY, m);
	char const *const what = kind_names[o->kind];
	if (!k)
	{
		report("%s %s put into memory that is gone", A_KIND(o->kind), what);
		return NULL;
	}
	if (o->memory)
		report("%s %s put into memory twice", A_KIND(o->kind), what);
	o->memory = m;
	o->memory_serial = k->serial;
	o->bound_at = at;
	if (o->kinds_allowed && !(o->kinds_allowed & 1u << k->memory_kind))
		report("%s %s in a kind of memory its requirements do not allow", A_KIND(o->kind), what);
	if (kind_flags(k->memory_kind) & VK_MEMORY_PROPERTY_PROTECTED_BIT)
		report("%s %s that is not protected in memory for protected ones", A_KIND(o->kind), what);
	if (o->alignment && at % o->alignment)
		report("%s %s at a place in its memory that its alignment does not allow", A_KIND(o->kind), what);
	if (o->needed > k->size || at > k->size - o->needed)
		report("%s %s that does not fit in its memory", A_KIND(o->kind), what);
	if (!o->needed)
		report("%s %s put into memory before its requirements were asked", A_KIND(o->kind), what);
	/* Check for overlap with other live images in this allocation.
	   If the card's buffer-image granularity exceeds one byte, report an allocation
	   used for both an image and a buffer, even if the earlier object is gone. */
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
	return k;
}

EXPORT VkResult vkBindImageMemory(VkDevice d, VkImage i, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *o, *allocation;
	FAIL_IF_ASKED(vkBindImageMemory);
	pthread_mutex_lock(&watch_lock);
	o = object_find(IMAGE, i);
	allocation = o ? object_place(o, m, at) : NULL;
	if (!allocation)
	{
		if (!o)
			report("an image put into memory that is gone itself");
		pthread_mutex_unlock(&watch_lock);
		return REFUSED;
	}
	if (allocation->hollow)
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
		report("a view made while the driver draws: the thread stands until that is done, and nobody answers for the "
			"window");
	pthread_mutex_unlock(&watch_lock);
	if (!image)
		return REFUSED;
	r = real_vkCreateImageView(d, i, a, v);
	if (r)
		return r;
	pthread_mutex_lock(&watch_lock);
	o = object_make(VIEW, *v);
	o->image_handle = i->image;
	o->parts = i->subresourceRange.aspectMask;
	image = object_find(IMAGE, i->image);
	if (image)
	{
		o->image_serial = image->serial;
		if (i->viewType == VIEW_OF_CUBES)
			check_feature(F_CUBE_ARRAY, "a view of cube maps in rows");
		if ((i->viewType == VK_IMAGE_VIEW_TYPE_CUBE || i->viewType == VIEW_OF_CUBES) &&
			!(image->flags & VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT))
			report("a cube view of an image that was not made for one");
		if (i->subresourceRange.baseMipLevel + i->subresourceRange.levelCount > image->levels ||
			i->subresourceRange.baseArrayLayer + i->subresourceRange.layerCount > image->layers)
			report("a view past its image's levels or layers");
		if (i->format != image->format)
			report("a view of another format than its image's");
		if ((image->usage & (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT)) && image->depth &&
			(i->subresourceRange.aspectMask & BOTH_PARTS) == BOTH_PARTS &&
			!(image->usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT))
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

/* ---- buffers ---- */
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
	real_vkGetBufferMemoryRequirements(d, b, m);
	record_requirements(BUFFER, b, buffer_kinds, m);
}

EXPORT VkResult vkBindBufferMemory(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *o, *allocation;
	FAIL_IF_ASKED(vkBindBufferMemory);
	pthread_mutex_lock(&watch_lock);
	o = object_find(BUFFER, b);
	allocation = o ? object_place(o, m, at) : NULL;
	if (!allocation)
	{
		if (!o)
			report("a buffer put into memory that is gone itself");
		pthread_mutex_unlock(&watch_lock);
		return REFUSED;
	}
	VkFlags const kind = kind_flags(allocation->memory_kind), both = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
	if (allocation->hollow)
		report("a buffer in memory that has no addresses");
	/* Count bindings to the card's own host-visible memory before the driver answers. */
	if (memory_kind_count && (kind & both) == both)
		seen_buffers++;
	if (o->usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT)
		allocation->copied_into = o->usage;
	pthread_mutex_unlock(&watch_lock);
	return real_vkBindBufferMemory(d, b, m, at);
}

/* ---- memory ---- */
EXPORT VkResult vkAllocateMemory(VkDevice d, const VkMemoryAllocateInfo *i, const void *a, VkDeviceMemory *m)
{
	VkMemoryAllocateInfo info = *i;
	VkResult r;
	struct object *o;
	double mb = (double)i->allocationSize / 1048576.0;
	int hollow = 0;
	/* WATCH_MB limits all allocations when the watch uses the host's memory types.
	   With simulated types it limits memory whose only property is device-local. A heap with its own
	   limit, such as the host-visible window into device memory, has a separate count. */
	uint32_t const kind = i->memoryTypeIndex;
	uint32_t const heap = memory_kind_count && kind < memory_kind_count ? memory_kinds[kind].heap : 0;
	int const own = !memory_kind_count || (kind < memory_kind_count &&
		memory_kinds[kind].flags == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
	FAIL_IF_ASKED(vkAllocateMemory);
	if (memory_kind_count && kind >= memory_kind_count)
	{
		report("memory asked of a kind the card has not");
		return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	if ((option_memory_mb && own && megabytes_live + mb > option_memory_mb) ||
		(!own && heap_mb[heap] && heap_live[heap] + mb > heap_mb[heap]))
	{
		calls_failed++;
		if (!option_hollow)
			return VK_ERROR_OUT_OF_DEVICE_MEMORY;
		hollow = 1;
	}
	if (memory_kind_count)
		info.memoryTypeIndex = 0;   /* Use type 0 for simulated types, even with WATCH_NODRAW. */
	__atomic_add_fetch(&threads_allocating, 1, __ATOMIC_SEQ_CST);
	call_slow("vkAllocateMemory");
	r = real_vkAllocateMemory(d, &info, a, m);
	__atomic_sub_fetch(&threads_allocating, 1, __ATOMIC_SEQ_CST);
	if (r)
		return r;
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
		if (allocations_live == LEAST_ALLOCATIONS + 1)
			report("over 4096 allocations at once (the least a card promises)");
	}
	pthread_mutex_unlock(&watch_lock);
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

static int has_cached_coherent_host_memory(void)
{
	VkFlags const all = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
		VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
	uint32_t k;
	for (k = 0; k < memory_kind_count && (memory_kinds[k].flags & all) != all; k++)
		;
	return k < memory_kind_count;
}

/* Check the allocation and the requested range. Record the mapping and where it ends.
   WATCH_HOLLOW can give the caller an allocation with no usable addresses when a memory
   limit is exceeded. For such a visible allocation the watch returns success
   with all address bits set even if it reports a bad range or a second mapping. */
EXPORT VkResult vkMapMemory(VkDevice d, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n, VkFlags f, void **p)
{
	struct object *o;
	int can_map, hollow = 0;
	FAIL_IF_ASKED(vkMapMemory);
	pthread_mutex_lock(&watch_lock);
	o = object_find(MEMORY, m);
	can_map = o && (!memory_kind_count || (kind_flags(o->memory_kind) & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT));
	if (!o)
		report("memory mapped that is gone");
	else if (!can_map)
		report("memory the processor cannot see is mapped");
	else
	{
		hollow = o->hollow;
		if (o->mapped)
			report("memory mapped that is mapped already");
		if (at >= o->size || (n != VK_WHOLE_SIZE && n > o->size - at))
			report("memory mapped past its end");
		if (memory_kind_count && o->copied_into &&
			!(kind_flags(o->memory_kind) & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) && has_cached_coherent_host_memory())
			report("a buffer copies go into (usage %x) in memory the processor reads uncached", o->copied_into);
	}
	pthread_mutex_unlock(&watch_lock);
	if (!can_map)
		return NOT_MAPPED;
	if (hollow)
		*p = (void *)(uintptr_t)-1;
	VkResult const result = hollow ? VK_SUCCESS : real_vkMapMemory(d, m, at, n, f, p);
	if (result == VK_SUCCESS)
	{
		pthread_mutex_lock(&watch_lock);
		o->mapped = 1;
		o->mapped_end = n == VK_WHOLE_SIZE ? o->size : at + n;
		o->mapping = at || hollow ? NULL : *p;
		pthread_mutex_unlock(&watch_lock);
	}
	return result;
}

EXPORT void vkUnmapMemory(VkDevice d, VkDeviceMemory m)
{
	struct object *o;
	int forward;
	pthread_mutex_lock(&watch_lock);
	o = object_find(MEMORY, m);
	forward = o && !o->hollow;
	if (!o)
		report("memory unmapped that is gone");
	else if (!o->mapped)
		report("memory unmapped that is not mapped");
	if (o)
	{
		o->mapped = 0;
		o->mapping = NULL;
	}
	pthread_mutex_unlock(&watch_lock);
	if (forward)
		real_vkUnmapMemory(d, m);
}

/* Check the mapped ranges, record the flush or invalidation for WATCH_STALE and pass the call to the driver.
   Return REFUSED without calling the driver if an allocation is gone or not mapped.
   Return VK_SUCCESS if the driver does not have the call.
   The watch records a flush or invalidation for the whole allocation even if the driver returns an error. */
static VkResult check_ranges(VkDevice d, uint32_t n, const VkMappedMemoryRange *r, int flush)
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
			return REFUSED;
		}
		/* Both ends must be aligned, except at the end of the allocation.
		   For VK_WHOLE_SIZE, check the end of the mapping. */
		if (r[k].offset % FLUSHED_AT_ONCE || (r[k].size != VK_WHOLE_SIZE && r[k].size % FLUSHED_AT_ONCE &&
			r[k].offset + r[k].size != o->size))
			report("memory %s from a place or for a size that is no multiple of 256 bytes (what a card may ask)",
				flush ? "flushed" : "asked to be seen");
		if (r[k].size == VK_WHOLE_SIZE && o->mapped_end % FLUSHED_AT_ONCE && o->mapped_end != o->size)
			report("memory %s to its end, which is not mapped and no multiple of 256 bytes (what a card may ask)",
				flush ? "flushed" : "asked to be seen");
		if (flush)
			o->flushed = submission_recorded;
		else
			o->card_wrote = 0;
	}
	pthread_mutex_unlock(&watch_lock);
	if (flush)
		return real_vkFlushMappedMemoryRanges ? real_vkFlushMappedMemoryRanges(d, n, r) : VK_SUCCESS;
	return real_vkInvalidateMappedMemoryRanges ? real_vkInvalidateMappedMemoryRanges(d, n, r) : VK_SUCCESS;
}

EXPORT VkResult vkFlushMappedMemoryRanges(VkDevice d, uint32_t n, const VkMappedMemoryRange *r)
{
	return check_ranges(d, n, r, 1);
}

EXPORT VkResult vkInvalidateMappedMemoryRanges(VkDevice d, uint32_t n, const VkMappedMemoryRange *r)
{
	return check_ranges(d, n, r, 0);
}

/* ---- WATCH_NODRAW: what stands in for the driver ---- */

/* Stand in for vkGetImageMemoryRequirements: give the image's size and alignment.
   The size is an estimate of 16 bytes per texel, with as much again for all smaller mip levels.
   record_requirements fills in the memory types. */
void own_image_size(VkDevice d, VkImage i, VkMemoryRequirements *m)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = object_find(IMAGE, i);
	m->size = m->alignment = 256;
	if (o)
	{
		VkDeviceSize const texels = (VkDeviceSize)o->width * o->height * o->slices * o->layers;
		VkDeviceSize const bytes = texels * 16 * (o->levels > 1 ? 2 : 1);
		m->size = (bytes + m->alignment - 1) & ~(m->alignment - 1);
	}
	pthread_mutex_unlock(&watch_lock);
}

/* Stand in for vkMapMemory: point *P at offset AT in bytes of the watch's own.
   The bytes start as zero and are made when the memory is first mapped. vkFreeMemory frees them.
   Return VK_ERROR_OUT_OF_HOST_MEMORY if the memory is gone or there is no room for the bytes. */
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

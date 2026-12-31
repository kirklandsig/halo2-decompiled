/* port/graphics/vulkan/shared_memory.h: Keeps a separate image for each target shape that shares a block of memory.
   Start at port_vk_image_of. When a target takes over the memory, port_vk_image_park saves any newer pixels
   from the previous image in the carry buffer (carried_ranges.h) or, if that fails, in the game's memory.
   A parked image holds no valid pixels. When its target returns, port_vk_upload in target_images.h fills it
   from the carry buffer or the game's memory. Outside check mode, a full clear can replace the upload.
   Part of graphics_vulkan.c. */

static int port_vk_copy_back(struct port_vulkan_image *image, int why);
static void port_vk_back_kind_count(int what, struct port_vulkan_image const *held, struct port_sampler const *s,
	DWORD mask);
static void port_vk_back_kind_retired(struct port_vulkan_image const *image, struct port_target const *target);
static int port_vk_depth_carry(struct port_vulkan_image *image);
static int port_vk_swizzled_carry(struct port_vulkan_image *image);

/* Returns the address just past the image's last row, including row padding. */
PORT_VK_INLINE DWORD port_vk_image_end(struct port_vulkan_image const *image)
{
	return image->physical + image->pitch * image->height;
}

/* Returns 1 if this address belongs to the image, active or parked. */
PORT_VK_INLINE int port_vk_image_covers(struct port_vulkan_image const *image, DWORD physical)
{
	return physical >= image->physical && physical - image->physical < image->pitch * image->height;
}

/* the image in use over this physical address, NULL for none */
static struct port_vulkan_image *port_vk_image_at(DWORD physical)
{
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (image->used && !image->parked && port_vk_image_covers(image, physical))
			return image;
	}
	return NULL;
}

/* Copies newer pixels back to memory for every active image that overlaps the
   requested range. Skips images with a shadow because the check keeps memory
   up to date. Returns 1 if all required copies succeed.
   The range is [physical, physical + bytes). A texture can span
   several targets because its faces and levels can each cover a different one.
   If written is set, the game is about to write and memory counts as newer
   from now on. For the notes, s is the texture being read or NULL. */
static int port_vk_images_to_memory(DWORD physical, DWORD bytes, int why, int written, struct port_sampler const *s)
{
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (!image->used || image->parked || image->shadow ||
			(physical >= image->physical ? physical - image->physical >= image->pitch * image->height :
			image->physical - physical >= bytes))
			continue;
		if (image->image_newer)
		{
			if (s)
				port_vk_back_kind_count(why, image, s, 0);
			if (!port_vk_copy_back(image, why))
				return 0;
			image->image_newer = 0;
		}
		if (written)
			image->memory_newer = 1;
	}
	return 1;
}

/* Tries to save newer pixels before switching to software. A lost or unresponsive card cannot copy them.
   Always returns 0, for the caller to hand on. */
static int port_vk_save_images_after_failure(char const *what, int retry)
{
	if (port_vulkan_state > 0)
	{
		/* (what could not be made may be the first sign of a lost card: the
		   card is asked, with a wait that the copies need anyway) */
		char const *waited;
		VkResult result = port_vk_wait_idle(0, NULL, &waited);
		if (result == VK_ERROR_DEVICE_LOST || result == VK_TIMEOUT)
			return port_vk_broke(result, what);
		if (result != VK_SUCCESS || port_vk_idle_out)
			port_vk_wait_pending();
		if (port_vk_hung)
			return port_vk_broke(VK_TIMEOUT, what);
		port_vk_images_to_memory(0, 0xffffffffu, PORT_DOWNLOAD_RETIRED, 0, NULL);
		port_vk_carry_access(0, 0xffffffffu);
		/* Short of memory, the backend can try to reopen the card a little later.
		   The copies may have found it lost themselves. */
		if (retry && port_vulkan_state > 0)
			return port_vk_broke(VK_ERROR_OUT_OF_DEVICE_MEMORY, what);
	}
	return port_vulkan_fail(what);
}

static int port_vk_save_images_and_disable(char const *what)
{
	return port_vk_save_images_after_failure(what, port_vk_short);
}

/* ---- the carry buffer (carried_ranges.h says what it is for) ---- */

/* the buffer, made when an image is first parked with pixels to carry */
static int port_vk_carry_ready(void)
{
	if (port_vk_carry_state == 0)
	{
		port_vk_carry_state = port_vk_host_buffer(PORT_VULKAN_CARRY_BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
			VK_BUFFER_USAGE_TRANSFER_DST_BIT, PORT_VK_FOR_BOTH, &port_vk_carry, &port_vk_carry_memory,
			&port_vk_carry_bytes) ? 1 : -1;
		if (port_vk_carry_state < 0)
			port_graphics_note("graphics: no buffer for the pixels of targets that share memory: they go through the "
				"memory, with a wait");
	}
	return port_vk_carry_state > 0;
}

/* Can the carry buffer hold the tightly packed image? In check mode the shadow tracks game memory instead. */
PORT_VK_INLINE int port_vk_carry_fits(struct port_vulkan_image const *image)
{
	return !image->shadow && image->pitch == image->width * 4 &&
		image->physical < PORT_VULKAN_CARRY_BYTES &&
		(uint64_t)image->pitch * image->height <= PORT_VULKAN_CARRY_BYTES - image->physical;
}

/* Only linear color images can go straight to the buffer without conversion. */
static int port_vk_carriable(struct port_vulkan_image const *image)
{
	return !image->depth && !image->swizzled && port_vk_carry_fits(image);
}

/* Selects overlapping ranges for a memory access, disjoint ones to free space before a split. */
PORT_VK_INLINE int port_vk_carry_selected(struct port_vk_range range, DWORD start, DWORD end, int outside)
{
	int const overlaps = range.start < end && start < range.end;
	return outside ? !overlaps : overlaps;
}

/* Waits for the card and copies each selected range back to memory. Returns 1 on success. */
static int port_vk_carry_settle(DWORD start, DWORD end, int outside)
{
	int i;
	/* (a software draw still queued may read or write that memory) */
	port_raster_wait(PORT_STEP_BACKEND);
	for (i = 0; i < port_vk_carried.count; i++)
		if (port_vk_carry_selected(port_vk_carried.at[i], start, end, outside))
			break;
	if (i == port_vk_carried.count)
		return 1;
	port_time_enter(PORT_TIME_MEMORY);
	if (!port_vk_flush(PORT_DRAIN_CARRIED))
	{
		port_time_leave();
		return 0;
	}
	for (i = 0; i < port_vk_carried.count;)
	{
		struct port_vk_range r = port_vk_carried.at[i];
		if (port_vk_carry_selected(r, start, end, outside))
		{
			memcpy(port_video_pointer(r.start), port_vk_carry_bytes + r.start, r.end - r.start);
			port_vk_carried.at[i] = port_vk_carried.at[--port_vk_carried.count];
		}
		else
			i++;
	}
	port_memory_changes();
	port_time_leave();
	port_vk_carry_count[PORT_CARRY_SETTLED]++;
	return 1;
}

/* the game is about to read or write its memory from physical on, BYTES
   of it: the carried bytes there come to the memory first */
static int port_vk_carry_access(DWORD physical, DWORD bytes)
{
	DWORD end = bytes > 0xffffffffu - physical ? 0xffffffffu : physical + bytes;
	return !port_vk_carried.count || port_vk_carry_settle(physical, end, 0);
}

/* Makes sure the table of carried ranges has a free entry before the bytes from START to END are
   taken out of it. A range that reaches past both ends is split into two (port_vk_ranges_remove).
   When the table is nearly full, the ranges that lie outside START to END are written back to
   memory, with a wait. Returns 0 if that wait fails. */
PORT_VK_INLINE int port_vk_carry_split_room(DWORD start, DWORD end)
{
	return port_vk_carried.count < PORT_VULKAN_RANGES - 1 || port_vk_carry_settle(start, end, 1);
}

/* Drops the carried bytes from START to END without writing them to memory: they are superseded.
   It drops them even if the wait to make room in the table fails. */
static void port_vk_carry_drop(DWORD start, DWORD end)
{
	port_vk_carry_split_room(start, end);
	port_vk_ranges_remove(&port_vk_carried, start, end);
}

/* an image's pixels come to the memory (a wait), counted by what asked;
   whatever was carried within its memory is older and is dropped */
static int port_vk_copy_back(struct port_vulkan_image *image, int why)
{
	DWORD end = port_vk_image_end(image);
	if (!port_vk_carry_split_room(image->physical, end))
		return 0;
	if (!port_vk_download_memory(image))
		return 0;
	port_slow_count(PORT_SLOW_BROUGHT_BACK, 1);
	port_vk_ranges_remove(&port_vk_carried, image->physical, end);
	port_target_counts.downloads++;
	if (why >= 0 && why < PORT_DOWNLOAD_REASONS)
		port_target_counts.downloads_by[why]++;
	return 1;
}

/* Parks the image so target can use its memory. If the image has newer pixels and the backend is on,
   record a copy to the same offsets in the carry buffer without waiting for it to finish.
   If the image cannot be carried, try to copy it back to game memory.
   Even if that copy fails, the image is parked and its pixels no longer count as newer. */
static void port_vk_image_park(struct port_vulkan_image *image, struct port_target const *target)
{
	DWORD end = port_vk_image_end(image);
	if (image->image_newer && port_vulkan_state > 0)
	{
		VkBufferImageCopy region;
		if (port_vk_carriable(image) && port_vk_carry_ready() && port_vk_begin() &&
			port_vk_ranges_add(&port_vk_carried, image->physical, end))
		{
			port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
			port_vk_copy_region(image, &region);
			region.bufferOffset = image->physical;
			port_time_count(PORT_COUNT_COPIES);
			port_vk_close_pass();
			/* (after what earlier commands did with the buffer's bytes) */
			port_vk_memory_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
				VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
			vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, port_vk_carry, 1,
				&region);
			port_vk_carry_busy_add(image->physical, end);
			port_vk_carry_count[PORT_CARRY_PARKED]++;
		}
		/* (a depth image's words, and a swizzled target's in its order) */
		else if (!port_vk_depth_carry(image) && !port_vk_swizzled_carry(image))
		{
			port_vk_back_kind_retired(image, target);
			port_vk_copy_back(image, PORT_DOWNLOAD_RETIRED);
		}
		image->image_newer = 0;
	}
	image->parked = 1;
	image->memory_newer = 1;
	image->stencils_apart = 0;
}

/* the bytes from start to end that are not carried go from the memory into the
   carry buffer, once no command recorded still reads or writes them there: the
   buffer then has all of them. 0 when that wait failed */
static int port_vk_carry_gaps(DWORD start, DWORD end)
{
	DWORD at = start;
	while (at < end)
	{
		DWORD gap_end = end;
		int i, carried = 0;
		for (i = 0; i < port_vk_carried.count && !carried; i++)
		{
			struct port_vk_range r = port_vk_carried.at[i];
			if (r.start <= at && at < r.end)
			{
				at = r.end;
				carried = 1;
			}
			else if (r.start > at && r.start < gap_end)
				gap_end = r.start;
		}
		if (carried)
			continue;
		if ((port_vk_carry_all_busy || port_vk_ranges_overlap(&port_vk_carry_busy, at, gap_end)) &&
			!port_vk_flush(PORT_DRAIN_CARRIED))
			return 0;
		memcpy(port_vk_carry_bytes + at, port_video_pointer(at), gap_end - at);
		at = gap_end;
	}
	return 1;
}

/* Fills gaps in the carry buffer from game memory and records a copy of the
   whole image from the buffer to the card. Returns 1 if the copy is recorded. */
static int port_vk_upload_carried(struct port_vulkan_image *image)
{
	DWORD start = image->physical, end = port_vk_image_end(image);
	VkBufferImageCopy region;
	if (!port_vk_carry_gaps(start, end))
		return 0;
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_vk_copy_region(image, &region);
	region.bufferOffset = start;
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	/* (after the copies that carried the bytes into the buffer) */
	port_vk_memory_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
	vkCmdCopyBufferToImage(port_vk_commands, port_vk_carry, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		&region);
	port_vk_carry_busy_add(start, end);
	image->memory_newer = 0;
	port_target_counts.uploads++;
	port_vk_carry_count[PORT_CARRY_FILLED]++;
	return 1;
}

/* Removes an image from the table. The backend tries to copy newer pixels to memory first.
   The image goes even if the copy fails. why is a PORT_DOWNLOAD_ reason for the notes. */
static void port_vk_image_retire(struct port_vulkan_image *image, int why)
{
	if (image->image_newer && !image->parked && port_vulkan_state > 0)
		port_vk_copy_back(image, why);
	port_vk_image_destroy(image);
}

/* The image of a target, or NULL. With create it is made or taken up again
   where it is not in use: every image that lies over any of the target's
   memory is parked first, and if a new slot is needed in a full table one image goes, a parked one
   before one in use, the one unused for longest */
static struct port_vulkan_image *port_vk_image_of(struct port_target const *target, int create)
{
	struct port_vulkan_image *slot = NULL, *oldest = NULL, *parked = NULL, *oldest_parked = NULL;
	DWORD end = target->physical + target->pitch * target->height;
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (!image->used)
		{
			if (!slot)
				slot = image;
			continue;
		}
		if (image->physical == target->physical && image->width == target->width &&
			image->height == target->height && image->pitch == target->pitch && image->depth == target->depth &&
			image->swizzled == target->swizzled)
		{
			if (!image->parked)
			{
				image->used_at = ++port_vulkan_clock;
				return image;
			}
			/* this target's own image, parked while another
			   target was over its memory */
			parked = image;
			continue;
		}
		if (create && !image->parked && image->physical < end &&
			target->physical < port_vk_image_end(image))
			port_vk_image_park(image, target);
		if (image->parked)
		{
			if (!oldest_parked || image->used_at < oldest_parked->used_at)
				oldest_parked = image;
			continue;
		}
		if (!oldest || image->used_at < oldest->used_at)
			oldest = image;
	}
	if (!create || port_vulkan_state <= 0)
		return NULL;
	if (parked)
	{
		/* Taken up again, it is filled from memory and the carry buffer.
		   Outside check mode, a full clear can replace the upload. */
		parked->parked = 0;
		parked->image_newer = 0;
		parked->memory_newer = 1;
		parked->used_at = ++port_vulkan_clock;
		port_vk_carry_count[PORT_CARRY_REUSED]++;
		return parked;
	}
	if (!slot)
	{
		/* (a parked image holds nothing) */
		if (oldest_parked)
			oldest = oldest_parked;
		port_vk_image_retire(oldest, PORT_DOWNLOAD_ROOM);
		slot = oldest;
	}
	if (!port_vk_image_create(slot, target))
	{
		/* The driver can run short making the image, its views or its transfer
		   buffer too. Retry a supported target under the usual limit on reopenings. */
		uint32_t const format = target->depth ? port_vk_depth_format : VK_FORMAT_B8G8R8A8_UNORM;
		VkExtent3D const size = { target->width, target->height, 1 };
		int const supported = port_vulkan_state > 0 && format &&
			port_vk_image_fits(format, port_vk_target_usage(target->depth), &size, 1, 1);
		port_vk_image_destroy(slot);
		port_vk_save_images_after_failure(target->depth ? "an image for the depth buffer could not be made" :
			"an image for a color target could not be made", supported);
		return NULL;
	}
	slot->used_at = ++port_vulkan_clock;
	return slot;
}

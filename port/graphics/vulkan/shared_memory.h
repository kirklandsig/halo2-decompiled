/* port/graphics/vulkan/shared_memory.h: targets of several shapes over one block of memory: whose image is whose, and the carry buffer between them */

/* the image whose memory holds this physical address: the one over the memory now, not a parked one */
static struct port_vulkan_image *port_vk_image_at(DWORD physical)
{
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (image->used && !image->parked && physical >= image->physical &&
			physical - image->physical < image->pitch * image->height)
			return image;
	}
	return NULL;
}

/* the images over any of the memory from physical on, BYTES of it (a
   texture's whole span, a container's): each that is newer than the memory
   comes to the memory, and with written the memory counts as newer from here
   on. A texture's first byte alone does not tell: a cube map's later faces,
   its levels and a larger texture may each lie over a target of their own.
   0 when a copy failed */
static int port_vk_copy_back(struct port_vulkan_image *image, int why);
static void port_vk_back_kind_count(int what, struct port_vulkan_image const *held, struct port_sampler const *s,
	DWORD mask);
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

static int port_vk_go_off(char const *what)
{
	if (port_vulkan_state > 0)
	{
		/* a device that is lost may first be seen by something
		   it does not make: asked, with a wait the copies need anyway */
		char const *waited;
		VkResult result = port_vk_wait_idle(0, NULL, &waited);
		if (result == VK_ERROR_DEVICE_LOST || result == VK_TIMEOUT)
			return port_vk_broke(result, what);
		port_vk_images_to_memory(0, 0xffffffffu, PORT_DOWNLOAD_RETIRED, 0, NULL);
		port_vk_carry_access(0, 0xffffffffu);
		/* for want of memory it is not for
		   good. (The copies may have found the device lost themselves) */
		if (port_vk_short && port_vulkan_state > 0)
			return port_vk_broke(VK_ERROR_OUT_OF_DEVICE_MEMORY, what);
	}
	return port_vulkan_fail(what);
}

/* ---- the carry buffer (carried_ranges.h says what it is for) ---- */

/* the buffer, made when an image is first parked with pixels to carry */
static int port_vk_carry_ready(void)
{
	if (port_vk_carry_state == 0)
	{
		port_vk_carry_state = port_vk_host_buffer(PORT_VULKAN_CARRY_BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
			VK_BUFFER_USAGE_TRANSFER_DST_BIT, PORT_VK_FOR_BOTH, &port_vk_carry, &port_vk_carry_memory, &port_vk_carry_bytes) ? 1 : -1;
		if (port_vk_carry_state < 0)
			port_graphics_note("graphics: no buffer for the pixels of targets that share memory: they go through the "
				"memory, with a wait");
	}
	return port_vk_carry_state > 0;
}

/* whether an image's pixels can be carried: a colour image whose rows lie
   in the memory with no bytes between them, within the buffer */
static int port_vk_carriable(struct port_vulkan_image const *image)
{
	return !image->depth && !image->swizzled && !image->shadow && image->pitch == image->width * 4 &&
		image->physical < PORT_VULKAN_CARRY_BYTES &&
		(uint64_t)image->pitch * image->height <= PORT_VULKAN_CARRY_BYTES - image->physical;
}

/* the carried bytes come to the memory and are carried no longer, once
   the host device has finished (a wait): those of every range that
   touches start to end, or (OUTSIDE set) of every range that does not;
   1 when done */
static int port_vk_carry_settle(DWORD start, DWORD end, int outside)
{
	int i, any = 0;
	/* the carried bytes go to the memory after every queued
	   software draw (graphics_target.h's port_raster_wait), as do the image's
	   rows below, and the memory is read for an image or a texture only
	   then */
	port_raster_wait(PORT_STEP_BACKEND);
	for (i = 0; i < port_vk_carried.count; i++)
		if ((port_vk_carried.at[i].start < end && start < port_vk_carried.at[i].end) != (outside != 0))
			any = 1;
	if (!any)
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
		if ((r.start < end && start < r.end) != (outside != 0))
		{
			memcpy(port_video_pointer(r.start), port_vk_carry_bytes + r.start, r.end - r.start);
			port_vk_carried.at[i] = port_vk_carried.at[--port_vk_carried.count];
		}
		else
			i++;
	}
	/* the memory changed (graphics_target.h's port_memory_changes) */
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

/* an image's pixels come to the memory (a wait), counted by what asked;
   whatever was carried within its memory is older and is dropped */
static int port_vk_copy_back(struct port_vulkan_image *image, int why)
{
	DWORD end = image->physical + image->pitch * image->height;
	/* room for a range cut in two: the other ranges go to the memory first */
	if (port_vk_carried.count >= PORT_VULKAN_RANGES - 1 && !port_vk_carry_settle(image->physical, end, 1))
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

/* an image is parked: another target comes over its memory. What it drew
   goes into the carry buffer where the memory has it (recorded: no wait),
   or, for an image that cannot be carried, back to the memory */
/* the copies back by kind (below, with the texture reads) */
static void port_vk_back_kind_retired(struct port_vulkan_image const *image, struct port_target const *target);
static int port_vk_depth_carry(struct port_vulkan_image *image);
static int port_vk_swizzled_carry(struct port_vulkan_image *image);

static void port_vk_image_park(struct port_vulkan_image *image, struct port_target const *target)
{
	DWORD end = image->physical + image->pitch * image->height;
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
			/* after what earlier commands did with the buffer's bytes */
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
}

/* an image filled over carried bytes: its bytes that are not carried go
   from the memory into the buffer (once no command recorded still reads
   or writes them there), then the buffer's bytes go to the image, in the
   image's own rows */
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
		if ((port_vk_carry_all_busy || port_vk_ranges_touch(&port_vk_carry_busy, at, gap_end)) && !port_vk_flush(PORT_DRAIN_CARRIED))
			return 0;
		memcpy(port_vk_carry_bytes + at, port_video_pointer(at), gap_end - at);
		at = gap_end;
	}
	return 1;
}

static int port_vk_upload_carried(struct port_vulkan_image *image)
{
	DWORD start = image->physical, end = start + image->pitch * image->height;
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
	/* after the copies into the buffer that carried them there */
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

/* an image leaves the table while its memory stays: the memory gets the
   pixels first when the image's are newer (why: another target over its
   memory, or room in the table) */
static void port_vk_image_retire(struct port_vulkan_image *image, int why)
{
	if (image->image_newer && !image->parked && port_vulkan_state > 0)
		port_vk_copy_back(image, why);
	port_vk_image_destroy(image);
}

/* the image of a target: the one over its memory when it has the target's
   shape; one of another shape or overlapping it is retired first, and
   when the table is full the one unused for longest is */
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
		if (image->parked)
		{
			if (!oldest_parked || image->used_at < oldest_parked->used_at)
				oldest_parked = image;
			continue;
		}
		if (create && image->physical < end && target->physical < image->physical + image->pitch * image->height)
		{
			/* it stays, parked; what it drew is carried on */
			port_vk_image_park(image, target);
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
		/* taken up again: it is filled anew before its first use, from
		   the memory and what is carried there */
		parked->parked = 0;
		parked->image_newer = 0;
		parked->memory_newer = 1;
		parked->used_at = ++port_vulkan_clock;
		port_vk_carry_count[PORT_CARRY_REUSED]++;
		return parked;
	}
	if (!slot)
	{
		/* a parked image holds nothing: the one unused for longest goes
		   first; with none, the image unused for longest */
		if (oldest_parked)
			oldest = oldest_parked;
		port_vk_image_retire(oldest, PORT_DOWNLOAD_ROOM);
		slot = oldest;
	}
	if (!port_vk_image_create(slot, target))
	{
		port_vk_image_destroy(slot);
		port_vk_go_off(target->depth ? "an image for the depth buffer could not be made" :
			"an image for a colour target could not be made");
		return NULL;
	}
	slot->used_at = ++port_vulkan_clock;
	return slot;
}

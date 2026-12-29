/* port/graphics/vulkan/memory_access.h: brings memory up to date before the game or the software
   path reads or writes it, copying back newer pixels and carried bytes. It names the depth format
   for the log and records which texture reads and clears require copies for the notes. At present
   time the optional check compares a target's image with memory.
   Part of graphics_vulkan.c. */

/* the depth buffer's format, for the log */
char const *port_vulkan_depth_format_name(void)
{
	if (port_vulkan_state <= 0 || !port_vk_depth_format)
		return "none (the depth buffer stays in the device's memory)";
	return port_vk_depth_float ? "32-bit float depth and 8-bit stencil" : "24-bit depth and 8-bit stencil";
}

/* Copies newer pixels and carried bytes back to memory before the game
   accesses an unknown number of bytes at physical. Use
   port_vulkan_memory_range when the size is known.
   If an active image covers the address, the copy covers the whole image.
   Otherwise, the backend checks for carried bytes in the next 4 MB.
   Outside check mode, memory then counts as newer because the game may
   write to it. why identifies what requested the copy for the notes. */
void port_vulkan_memory_access(DWORD physical, int why)
{
	struct port_vulkan_image *image;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_at(physical) : NULL;
	/* with the check the memory is never behind the image, and what the
	   game writes is found by comparing (port_vk_upload_changes) */
	if (image && !image->shadow)
	{
		if (image->image_newer)
		{
			port_vk_copy_back(image, why);
			image->image_newer = 0;
		}
		image->memory_newer = 1;
	}
	/* Copy carried bytes back over the whole image. Without an image,
	   allow 4 MB from physical, enough for the game's largest surface. */
	if (port_vulkan_state > 0 && port_vk_carried.count)
		port_vk_carry_access(image ? image->physical : physical,
			image ? image->pitch * image->height : PORT_VULKAN_CARRY_REACH);
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Copies back newer pixels and carried bytes for the given memory range.
   written tells whether the caller may change the memory. A texture read
   leaves the images' memory_newer flags alone. */
void port_vulkan_memory_range(DWORD physical, DWORD bytes, int why, int written)
{
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		port_vk_images_to_memory(physical, bytes, why, written, NULL);
		port_vk_carry_access(physical, bytes);
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Counts, by kind, a clear of some channels that is about to be done in the memory
   (port_vk_back_kinds). It counts only where the image's newer pixels must come to
   the memory for it. mask: the color word's bytes that the clear writes */
void port_vulkan_clear_kind(DWORD physical, DWORD mask)
{
	struct port_vulkan_image *image;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_at(physical) : NULL;
	if (image && !image->shadow && image->image_newer)
		port_vk_back_kind_count(PORT_DOWNLOAD_CLEAR, image, NULL, mask);
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Writes the counted kinds of copies back to the memory (port_vk_back_kinds) into text, for the notes, with "; "
   between them, or "none". What does not fit in room is cut off */
void port_vulkan_back_kinds_text(char *text, size_t room)
{
	size_t used = 0;
	int i, n;
	if (!room)
		return;
	text[0] = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < PORT_VK_BACK_KINDS && port_vk_back_kinds[i].count; i++)
	{
		struct port_vk_back_kind const *k = &port_vk_back_kinds[i];
		if (k->what == PORT_DOWNLOAD_RETIRED)
			n = snprintf(text + used, room - used, "%s%lu: a %lu x %lu %s image (pitch %lu%s), newer than the memory, "
				"parked or retired for a %lu x %lu %s target (pitch %lu%s) at +0x%lx",
				used ? "; " : "", k->count, (unsigned long)k->target_width, (unsigned long)k->target_height,
				k->target_depth ? "depth" : "colour", (unsigned long)k->target_pitch,
				k->target_swizzled ? ", swizzled" : "", (unsigned long)k->width, (unsigned long)k->height,
				k->other_depth ? "depth" : "colour", (unsigned long)k->pitch, k->other_swizzled ? ", swizzled" : "",
				(unsigned long)k->offset);
		else if (k->what == PORT_DOWNLOAD_CLEAR)
			n = snprintf(text + used, room - used, "%s%lu: a clear of the bytes %08lx of a %lu x %lu target (pitch %lu%s)",
				used ? "; " : "", k->count, (unsigned long)k->format, (unsigned long)k->target_width,
				(unsigned long)k->target_height, (unsigned long)k->target_pitch, k->target_swizzled ? ", swizzled" : "");
		else
			n = snprintf(text + used, room - used, "%s%lu: a texture read of a %lu x %lu %s target (pitch %lu%s) at "
				"+0x%lx, format 0x%02lx, %lu x %lu, pitch %lu, %s%s%s%s%s, %lu level%s",
				used ? "; " : "", k->count, (unsigned long)k->target_width, (unsigned long)k->target_height,
				k->target_depth ? "depth" : "colour", (unsigned long)k->target_pitch,
				k->target_swizzled ? ", swizzled" : "", (unsigned long)k->offset, (unsigned long)k->format,
				(unsigned long)k->width, (unsigned long)k->height, (unsigned long)k->pitch,
				k->swizzled ? "swizzled" : "in rows", k->linear ? ", linear coordinates" : "", k->cube ? ", cube" : "",
				k->volume ? ", volume" : "", k->palette ? ", palette" : "", (unsigned long)k->levels,
				k->levels == 1 ? "" : "s");
		if (n < 0 || (size_t)n >= room - used)
			break;
		used += (size_t)n;
	}
	if (port_vk_back_kinds_other && used < room)
		snprintf(text + used, room - used, "%s%lu of other kinds", used ? "; " : "", port_vk_back_kinds_other);
	pthread_mutex_unlock(&port_vulkan_lock);
	if (!text[0])
		snprintf(text, room, "none");
}

/* How many partial colour clears the backend has drawn. */
unsigned long port_vulkan_clear_some_done(void)
{
	unsigned long n;
	pthread_mutex_lock(&port_vulkan_lock);
	n = port_vk_clear_some_count;
	pthread_mutex_unlock(&port_vulkan_lock);
	return n;
}

/* Brings a target's image up to date with memory and submits the recorded
   commands at present time. Returns 0 if there is no image or the update,
   submission or required wait fails. Otherwise it returns 1.
   With the check enabled, it also tries to compare the image with memory.
   The comparison does not change the return value. */
int port_vulkan_settle(struct port_target const *target)
{
	struct port_vulkan_image *image;
	int settled = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
	{
		/* Only the check needs to wait here to compare the image with memory. */
		settled = port_vk_bring_memory(image) && (image->shadow ? port_vk_flush(PORT_DRAIN_PRESENT) : port_vk_give(1));
		if (settled && image->shadow)
		{
			/* the check's time (graphics_time.c) */
			port_time_enter(PORT_TIME_CHECK);
			port_vk_check_frame(image);
			port_time_leave();
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return settled;
}

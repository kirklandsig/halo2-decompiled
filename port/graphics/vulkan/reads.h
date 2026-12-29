/* port/graphics/vulkan/reads.h: a target's image read back, compared with the memory, or dropped with it. Each call takes
   the backend's lock. graphics_vulkan.h says what the callers rely on.
   Part of graphics_vulkan.c. */

/* Upload any changes from memory and wait for the device before a read.
   Return 0 if the target has no active image or either step fails. */
int port_vulkan_sync(struct port_target const *target)
{
	struct port_vulkan_image *image;
	int synced = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
		synced = port_vk_bring_memory(image) && port_vk_flush(PORT_DRAIN_SYNC);
	pthread_mutex_unlock(&port_vulkan_lock);
	return synced;
}

/* Copy the image as it stands into pixels, width * 4 bytes per row.
   Call port_vulkan_sync first to include changes from memory.
   Return 1 on success. */
int port_vulkan_read(struct port_target const *target, unsigned char *pixels)
{
	struct port_vulkan_image *image;
	int read = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
		read = port_vk_download(image, pixels, (size_t)image->width * 4);
	pthread_mutex_unlock(&port_vulkan_lock);
	return read;
}

/* Compares each active swizzled target's image with its pixels in memory.
   This runs at present with the check enabled. It first copies the game's changes into the image.
   port_target_counts counts the images compared, those that differ by at most one step in any byte
   and those that differ by more. The log reports the first eight images in the last group. */
void port_vulkan_check_swizzled(void)
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < PORT_VULKAN_IMAGES && port_vulkan_state > 0; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		unsigned char const *memory;
		unsigned long pixels = 0, first = 0;
		size_t at, count;
		int most = 0;
		if (!image->used || image->parked || !image->swizzled || !image->shadow || !port_vk_bring_memory(image) ||
			!port_vk_to_staging(image, PORT_DRAIN_COPY_BACK))
			continue;
		memory = port_vk_memory_rows(image);
		if (!memory)
			continue;
		count = (size_t)image->width * image->height;
		for (at = 0; at < count; at++)
		{
			DWORD drawn = ((DWORD const *)image->staging_bytes)[at], kept = ((DWORD const *)memory)[at];
			int apart;
			if (drawn == kept)
				continue;
			if (!pixels++)
				first = (unsigned long)at;
			apart = port_vk_bytes_apart(drawn, kept);
			if (apart > most)
				most = apart;
		}
		port_target_counts.swizzled_checked++;
		if (pixels && most <= 1)
			port_target_counts.swizzled_near++;
		else if (pixels && port_target_counts.swizzled_different++ < 8)
			fprintf(stderr, "graphics: check: frame %lu: the image of a swizzled %lu x %lu target differs from the "
				"device's memory in %lu pixels, first at %lu, %lu, %d steps apart in a byte at most\n",
				port_graphics.swaps + 1, (unsigned long)image->width, (unsigned long)image->height, pixels,
				first % image->width, first / image->width, most);
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Drop the carried bytes for the whole image before freeing it. */
static void port_vk_forget_image(struct port_vulkan_image *image)
{
	port_vk_carry_drop(image->physical, image->physical + image->pitch * image->height);
	port_vk_image_destroy(image);
}

/* The resource is about to be freed. Drop every active or parked image
   covering physical and discard the carried bytes for each image. */
void port_vulkan_forget(DWORD physical)
{
	struct port_vulkan_image *image;
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		/* Drop the active image first. When the range table is nearly full, a drop writes the
		   carried bytes outside its own range back to memory (port_vk_carry_split_room).
		   If a smaller parked image went first, those could be bytes of the active image,
		   which are to be discarded. */
		while ((image = port_vk_image_at(physical)) != NULL)
			port_vk_forget_image(image);
		for (i = 0; i < PORT_VULKAN_IMAGES; i++)
		{
			image = &port_vulkan_images[i];
			if (image->used && image->parked && port_vk_image_covers(image, physical))
				port_vk_forget_image(image);
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

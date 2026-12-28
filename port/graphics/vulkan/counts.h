/* port/graphics/vulkan/counts.h: counts of the backend's work, for the notes beside a frame file and for the tests
   (graphics_test_calls.h and graphics_vulkan.h say what each number of a list is).
   Device release and shutdown also discard target images here. A busy test calls port_vulkan_memory_marked
   because the game may write a texture's memory afterward. port_vulkan_computes reports queue support for compute shaders.
   Part of graphics_vulkan.c. */

void port_vulkan_submit_counts(unsigned long counts[3])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_submits_unwaited;
	counts[1] = port_vk_fence_waits;
	counts[2] = port_vk_window_frames;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Discard every target image on device release or shutdown. The caller holds the backend lock. */
static void port_vk_destroy_target_images(void)
{
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
		port_vk_image_destroy(&port_vulkan_images[i]);
}

void port_vulkan_forget_all(void)
{
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
		port_vk_destroy_target_images();
	port_vk_carried.count = 0;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* In order, texture comparisons, differences found, comparisons skipped because the
   texture is current in this epoch, and bytes held in the saved copies. */
void port_vulkan_texture_compare_counts(unsigned long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_compare_count, sizeof(port_vk_compare_count));
	counts[3] = 0;
	for (i = 0; i < port_vk_texture_top; i++)
		counts[3] += port_vk_textures[i].kept_size;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Marks textures whose bytes or palette overlap this memory and returns the number newly marked.
   Clearing a texture's comparison epoch makes its next draw compare its bytes with the saved copy.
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

/* In order, byte images created, four-float images created, byte images filled and
   failed attempts to stage texels as bytes. The lighter path can retry with rounded bytes. */
void port_vulkan_texture_byte_counts(unsigned long long counts[4])
{
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_byte_counts, sizeof(port_vk_byte_counts));
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* In order, texture table capacity, highest slot reached plus one,
   peak image bytes and textures evicted to make room. */
void port_vulkan_texture_room_counts(unsigned long long counts[4])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = (unsigned long long)port_vk_texture_rooms();
	counts[1] = (unsigned long long)port_vk_texture_top;
	counts[2] = port_vk_room_counts[0];
	counts[3] = port_vk_room_counts[1];
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Returns the number of images created and the number of times they are filled.
   Each image texel packs the bytes of the four neighboring texels used for a filtered read
   (texel_formats.h). */
void port_vulkan_texture_four_counts(unsigned long long counts[2])
{
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_four_counts, sizeof(port_vk_four_counts));
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Combined shader and pipeline counts, in order, for lookups, entries skipped
   because their hashes differ and entries with matching hashes. */
void port_vulkan_lookup_counts(unsigned long long counts[3])
{
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_lookups, sizeof(port_vk_lookups));
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* counts[0..1] give texture comparisons and bytes compared.
   counts[2..5] give target comparisons, depth comparisons among them,
   target comparisons that found changes and total target bytes compared. */
void port_vulkan_memory_compare_counts(unsigned long long counts[PORT_COMPARED_COUNTS])
{
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_memory_compares, sizeof(port_vk_memory_compares));
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Depth buffers converted to colour textures on the card, then reads left to video memory. */
void port_vulkan_depth_colour_counts(unsigned long counts[2])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_depth_reads_of[0].made;
	counts[1] = port_vk_depth_reads_of[0].left;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* whether the host device's queue runs compute shaders: not every one does */
int port_vulkan_computes(void)
{
	return port_vulkan_state > 0 && port_vk_queue_computes;
}

/* depth images parked with their words carried on the host
   device (no copy back) */
unsigned long port_vulkan_depth_carried(void)
{
	unsigned long count;
	pthread_mutex_lock(&port_vulkan_lock);
	count = port_vk_depth_carried;
	pthread_mutex_unlock(&port_vulkan_lock);
	return count;
}

/* Reports how the backend supplies depth textures.
   counts[0] counts conversions to raw shadow map depths on the host device.
   counts[1] counts raw depth reads that go through video memory.
   counts[2] counts reads that reuse raw depths from an earlier draw because
   the shadow map is unchanged.
   counts[3] counts reads that reuse depth buffer words from an earlier draw. */
void port_vulkan_shadow_raw_counts(unsigned long counts[4])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_depth_reads_of[1].made;
	counts[1] = port_vk_depth_reads_of[1].left;
	counts[2] = port_vk_depth_reads_of[1].again;
	counts[3] = port_vk_depth_reads_of[0].again;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* The seven counts follow the PORT_CARRY_ enum in carried_ranges.h, from PARKED through TURNS. */
void port_vulkan_carry_counts(unsigned long counts[PORT_CARRY_COUNTS])
{
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_carry_count, sizeof(port_vk_carry_count));
	pthread_mutex_unlock(&port_vulkan_lock);
}

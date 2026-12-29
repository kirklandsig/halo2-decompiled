/* port/graphics/vulkan/handed_on.h: discards Vulkan images without writing their pixels back
   when the runtime reports that the game has given their memory to a new user.
   Part of graphics_vulkan.c.

   The game calls the platform's page protection right after it has handed a part
   of its physical memory on (port/runtime/host_memory.h lists the callers), and
   the runtime passes successful calls on to here while the callback is installed:

   - the texture cache lends a block, and takes it back (texture_cache_borrow_memory,
     texture_cache_take_back_block);
   - a render surface is made in lent memory or above it
     (render_target_create_temporary, render_target_create_permanent);
   - a map, the game's state or the movie player gets a block of its own
     (physical_memory_malloc_low, game_state_lifecycle.cpp,
     game_state_module_callbacks.cpp, movie_player.cpp).

   The new user writes the memory next, so an image written back later would lie
   over its data: a level's tags may lie where a render surface of the last level
   was, and the game stops at the first damaged one. The protection asked for makes
   no difference: each call follows a handing on, and a write back would fault on
   pages made read-only, as the movie player's are. A texture that was made from
   the memory stays, as its kept copy can be compared with the memory on a later read. */

/* Discards images that overlap the length bytes starting at physical while the backend is on.
   If the backend is still on, it also drops any newer bytes the carry buffer holds for that
   range without writing them back to game memory. Returns the number of discarded images
   that held pixels. Parked images hold none and do not count. */
unsigned port_vulkan_handed_on(DWORD physical, DWORD length)
{
	uint64_t end = (uint64_t)physical + length;
	unsigned dropped = 0;
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; port_vulkan_state > 0 && length && i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (image->used && image->physical < end &&
			physical < (uint64_t)image->physical + (uint64_t)image->pitch * image->height)
		{
			/* a parked image holds nothing: it goes uncounted */
			if (!image->parked)
			{
				if (image->image_newer)
					port_target_counts.images_dropped_newer++;
				dropped++;
			}
			port_vk_image_destroy(image);
		}
	}
	/* what was carried for that memory is dropped with it */
	if (port_vulkan_state > 0 && length && port_vk_carried.count)
		port_vk_carry_drop(physical, end > 0xffffffffu ? 0xffffffffu : (DWORD)end);
	port_target_counts.memory_handed_on++;
	port_target_counts.images_dropped += dropped;
	pthread_mutex_unlock(&port_vulkan_lock);
	return dropped;
}

/* Waits for queued software draws and clears on the affected pages, then discards Vulkan images
   over the reassigned memory. The runtime calls it after each protection change (host_memory.h)
   on the game thread that requested it, with no runtime lock held. */
static void PORT_HOST_CALL port_vk_memory_handed_on(void *address, size_t length, unsigned long protection)
{
	(void)protection;
	/* The queued software draws and clears that read or write this memory are drawn first. The
	   wait is for whole pages, as the game's call counts them. The game may name the memory by
	   either of its two views; the queue knows it by one address, which is the one waited for */
	{
		DWORD const physical = port_video_physical(address);
		size_t const page_mask = PORT_VK_PAGE - 1;
		port_raster_wait_memory(port_video_pointer(physical & ~(DWORD)page_mask),
			((physical & page_mask) + length + page_mask) & ~page_mask);
	}
	if (length > 0xffffffffu)
		length = 0xffffffffu;
	port_vulkan_handed_on(port_video_physical(address), (DWORD)length);
}

unsigned long port_vulkan_images_dropped(void)
{
	return port_target_counts.images_dropped;
}

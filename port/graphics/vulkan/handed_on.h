/* port/graphics/vulkan/handed_on.h: memory that the game gives to a new user.
   The images over it go, and their pixels are not written back.

   The game calls the platform's page protection right after it has handed a part
   of its physical memory on (port/runtime/host_memory.h lists the callers), and
   the runtime passes each such call on to here:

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
   the memory stays, as it is compared with the memory before it is read again. */

/* the images over LENGTH bytes from PHYSICAL on, and what is carried for that
   memory, go; returns how many images held pixels */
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
			if (image->parked)
			{
				port_vk_image_destroy(image);
				continue;
			}
			if (image->image_newer)
				port_target_counts.images_dropped_newer++;
			port_vk_image_destroy(image);
			dropped++;
		}
	}
	/* what was carried for that memory is dropped with it, not
	   written there (ranges outside it go to their memory first when the
	   table has no room for a range cut in two) */
	if (port_vulkan_state > 0 && length && port_vk_carried.count)
	{
		DWORD stop = end > 0xffffffffu ? 0xffffffffu : (DWORD)end;
		if (port_vk_carried.count >= PORT_VULKAN_RANGES - 1)
			port_vk_carry_settle(physical, stop, 1);
		port_vk_ranges_remove(&port_vk_carried, physical, stop);
	}
	port_target_counts.memory_handed_on++;
	port_target_counts.images_dropped += dropped;
	pthread_mutex_unlock(&port_vulkan_lock);
	return dropped;
}

/* The runtime's call after each change of protection (host_memory.h), with the
   game's address and its protection word: on the thread of the game that asked,
   with no lock of the runtime's held */
static void PORT_HOST_CALL port_vk_memory_handed_on(void *address, size_t length, unsigned long protection)
{
	(void)protection;
	/* the queued software draws and clears that read or write the memory are drawn first. It
	   is waited for in whole pages, as the game's call counts them, by the address the device itself
	   keeps for it (either view of the console's memory comes here) */
	{
		DWORD physical = port_video_physical(address);
		port_raster_wait_memory(port_video_pointer(physical & ~0xfffu),
			(((size_t)physical & 0xfff) + length + 0xfff) & ~(size_t)0xfff);
	}
	if (length > 0xffffffffu)
		length = 0xffffffffu;
	port_vulkan_handed_on(port_video_physical(address), (DWORD)length);
}

unsigned long port_vulkan_images_dropped(void)
{
	return port_target_counts.images_dropped;
}

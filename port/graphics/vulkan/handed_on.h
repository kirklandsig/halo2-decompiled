/* port/graphics/vulkan/handed_on.h: memory that gets a new user: the images over it go, unwritten */

/* ---- memory the game hands on ---- */

/* The game says when part of its physical memory gets a new user: right
   after it hands the memory on it calls the platform's page-protection
   call (port/runtime/host_memory.h lists the callers): the texture
   cache's lend of a block (texture_cache_borrow_memory, texture_cache_bitmaps.cpp:
   PAGE_READWRITE) and its taking back (texture_cache_take_back_block: PAGE_READWRITE |
   PAGE_WRITECOMBINE), a render surface made in memory the cache lent
   (render_target_create_temporary, render_targets.cpp) or above it (render_target_create_permanent), a
   block of a map's physical memory (physical_memory_malloc_low,
   map_tags_and_load_progress.cpp), the game state's memory (game_state_lifecycle.cpp,
   game_state_module_callbacks.cpp) and the movie player's (movie_player.cpp: its
   whole block PAGE_READONLY when a movie starts). Every image over any of
   that memory goes, its pixels not copied back: the memory's new user
   writes it next, and an image written back later would overwrite that.
   Stop 13 (port/link/README.md) was such a write: render surface 18
   (render_target_create_temporary(18, 640, 480)) is memory the cache lends; the cache took
   it back at a map switch, its image stayed, and in the next level's
   first frames the image (mostly zero bytes) was written back over the
   new level's tag block when a texture inside that memory was read
   (port_vk_texture_of). Every protection the game passes counts the same:
   each of its calls follows a handing on, and pages made read-only (the
   movie player's) would fault under a write back. A texture the backend
   uploaded from that memory stays: it is hashed again at each read and
   follows the memory. */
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

/* the runtime's call (host_memory.h): after each change of protection it
   made, with the game's address (physical | 0x80000000, the range rounded
   out to whole pages) and the game's protection word, on the game's thread
   that asked, with no runtime lock held */
static void PORT_HOST_CALL port_vk_memory_handed_on(void *address, size_t length, unsigned long protection)
{
	(void)protection;
	/* the memory's new user writes it next, so the queued software draws and clears that read or
	   write it are drawn first (one may write a surface made in that memory, or read a texture in
	   it): whole pages, as the game's call counts them, by the address the device itself keeps for
	   that memory (either view of the console's memory comes here) */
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

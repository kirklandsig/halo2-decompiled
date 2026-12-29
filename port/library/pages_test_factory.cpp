/* Makes the game's holder and allocator for pages_test.cpp. Both classes are
   private to the game file that is included here. */
#include "network_memory_initialize.cpp"

/* Construct the holder in storage and its page heap in arena.
   Return null if the holder does not fit. On success, set *page_counter to point
   to the holder's count of pages in use. It counts live blocks separately. */
extern "C" s_allocator_globals *__cdecl make_holder(void *storage, unsigned bytes, void *arena, long size,
	long **page_counter)
{
	if (bytes < sizeof(s_allocator_holder))
		return 0;
	s_allocator_holder *holder = new (storage) s_allocator_holder(arena, size);
	*page_counter = &holder->pages_in_use;
	return (s_allocator_globals *)holder;
}

/* Construct just the allocator in the caller's storage. Require an exact size to check the game's layout. */
extern "C" c_allocator *__cdecl make_network_allocator(void *storage, unsigned bytes, void *heap)
{
	if (bytes != sizeof(c_network_page_allocator))
		return 0;
	return (c_allocator *)new (storage) c_network_page_allocator(heap);
}

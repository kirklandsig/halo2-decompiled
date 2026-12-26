/* Makes the game's holder and allocator for pages_test.cpp. Both classes are
   private to the game file that is included here. */
#include "network_memory_initialize.cpp"

extern "C" s_allocator_globals *__cdecl test_holder(void *storage, unsigned bytes, void *arena, long size, long **page_counter)
{
	if (bytes < sizeof(s_allocator_holder))
		return 0;
	s_allocator_holder *holder = new (storage) s_allocator_holder(arena, size);
	*page_counter = &holder->blocks;
	return (s_allocator_globals *)holder;
}

extern "C" c_allocator *__cdecl test_page_object(void *storage, unsigned bytes, void *heap)
{
	if (bytes != sizeof(c_network_page_allocator))
		return 0;
	return (c_allocator *)new (storage) c_network_page_allocator(heap);
}

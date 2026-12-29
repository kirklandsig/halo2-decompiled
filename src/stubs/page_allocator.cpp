// Empty stand-ins for the constructors and the destructor of two library classes: the interface through which whole
// pages are fetched, and the allocator that divides them into blocks. The library itself is not part of this source.
// src/network/network_memory_initialize.cpp makes the one object of each and tells what the arguments mean.
// They are compiled on their own, which keeps the library's calling conventions.
#include "base_definitions.h"
#include "page_heap.h"

class c_paged_heap_allocator
{
public:
	c_paged_heap_allocator(void *small_sizes, void *large_sizes, long recent_page_count, long recent_page_delay,
		long page_list_count, long kept_free_bytes, void *bit_vector_sizes, void *heap, long reuses_freed_blocks,
		long shares_pages, long small_step, long large_step, long needs_locks);
	virtual void v0() {} // gives the class a table of virtual functions, like the library's own

	byte unknown04[0x30];
};

// @stub 0x32a850
c_paged_heap_allocator::c_paged_heap_allocator(void *small_sizes, void *large_sizes, long recent_page_count,
	long recent_page_delay, long page_list_count, long kept_free_bytes, void *bit_vector_sizes, void *heap,
	long reuses_freed_blocks, long shares_pages, long small_step, long large_step, long needs_locks)
{
}

// @stub 0x329d20
c_page_allocator::c_page_allocator()
{
}

// @stub 0x329e10
c_page_allocator::~c_page_allocator()
{
}

// stubs for game functions not decompiled yet, called by the memory, voice and callback-table code
#include "loop_allocator.h"
#include "physical_memory.h"

struct s_sound_wma_codec_view;

/* library base of the allocator over the page heap (src/network_memory_initialize.cpp) */
class c_paged_heap_allocator
{
public:
	c_paged_heap_allocator(void *a1, void *a2, long a3, long a4, long a5, long a6, void *a7, void *heap, long a9, long a10, long a11, long a12, long a13);
	virtual void v0() {}

	byte unknown04[0x30];
};

// @stub 0x32a850
c_paged_heap_allocator::c_paged_heap_allocator(void *a1, void *a2, long a3, long a4, long a5, long a6, void *a7, void *heap, long a9, long a10, long a11, long a12, long a13)
{
}


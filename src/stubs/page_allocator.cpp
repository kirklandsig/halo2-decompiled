// Empty stand-ins for the constructors and the destructor of two library classes: the page heap, and the
// allocator built on it. The library itself is not part of this source.
// They are compiled on their own, which keeps the library's calling conventions.
#include "base_definitions.h"
#include "ring_buffer_and_page_heap.h"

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

// @stub 0x329d20
c_page_allocator::c_page_allocator()
{
}

// @stub 0x329e10
c_page_allocator::~c_page_allocator()
{
}

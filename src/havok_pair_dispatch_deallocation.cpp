// @flags /O2 /GL-
// The broad phase releases its pair listeners, simulation islands and listener tables
// using the allocation size and tag for each kind of object.

#include "physics_allocator.h"

#include "pair_island_recorder.h"

// The listener's deleting destructor releases the four-byte base object under tag 0x1c.
// @retail 0x30c0e0 deleting c_havok_broadphase_pair_listener

struct s_havok_island_allocation_header
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// An island records its allocation size in its reference count header.
// @retail 0x30c110
void __cdecl havok_simulation_island_free_block(s_havok_island_allocation_header *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x2d);
}

// The 260-byte block holds 64 listener pointers and the default listener.
// @retail 0x30c130
void __cdecl havok_pair_dispatch_table_free(void *block)
{
	havok_allocator()->release(block, 0x104, 0x22);
}

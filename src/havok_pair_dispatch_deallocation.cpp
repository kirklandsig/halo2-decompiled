// @flags /O2 /GL-
// Havok (third-party physics library): a 4-byte object's deleting
// destructor, and blocks given back to the allocator.
#include "physics_allocator.h"

#include "pair_island_recorder.h"

// Returns a simulation island block to the allocator using the size recorded in its header.
// @retail 0x30c0e0 deleting c_havok_broadphase_pair_listener

struct s_havok_island_allocation_header
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// Returns a simulation island block to the allocator using the size recorded in its header.
// @retail 0x30c110
void __cdecl havok_simulation_island_free_block(s_havok_island_allocation_header *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x2d);
}

// Returns the block containing the pair dispatch table and its default listener to the allocator.
// @retail 0x30c130
void __cdecl havok_pair_dispatch_table_free(void *block)
{
	havok_allocator()->release(block, 0x104, 0x22);
}

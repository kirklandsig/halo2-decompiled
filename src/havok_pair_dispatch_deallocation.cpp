// @flags /O2 /GL-
// Pair listeners, simulation islands and listener tables return to the allocator
// using the allocation size and tag for each kind of object.

#include "physics_allocator.h"
#include "havok_pair_dispatch.h"
#include "havok_simulation_island.h"

// The listener's deleting destructor releases the four-byte base object under tag 0x1c (k_pair_listener_tag).
// The compiler generates it from c_havok_broadphase_pair_listener in pair_island_recorder.h.
// @retail 0x30c0e0 deleting c_havok_broadphase_pair_listener

// Release the simulation island's block to the allocator.
// The island records its allocation size in its reference count header.
// @retail 0x30c110
void __cdecl havok_simulation_island_free_block(s_havok_block_header *island)
{
	havok_allocator()->release(island, island->allocation_size, k_havok_island_memory_class);
}

// Release the pair dispatch table to the allocator.
// Its 260-byte block holds 64 listener pointers and the default listener.
// @retail 0x30c130
void __cdecl havok_pair_dispatch_table_free(void *block)
{
	havok_allocator()->release(block, sizeof(c_havok_pair_dispatch_table), c_havok_pair_dispatch_table::block_category);
}

// @flags /O2 /GL-
// If construction of a physics world fails, the matching delete operator returns its block to the
// physics allocator using the size saved at offset 4.
#include "physics_allocator.h"

// Releases the world's storage to the physics allocator.
// The world uses allocation tag 0x2a and records the block size in bytes.
// @retail 0x311120
void __cdecl physlib_world_free_storage(s_physlib_block_header *object)
{
	physlib_allocator()->release(object, object->allocation_size, 0x2a);
}

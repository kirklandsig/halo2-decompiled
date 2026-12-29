// @flags /O2 /GL-
// This is the original operator delete for query volumes. PHYSLIB_REFERENCED_NEW defines it for the volume classes.
// It returns the block to the allocator with tag 0x2c and the size recorded four bytes into the object.

#include "physics_allocator.h"
#include "observed_query_volume.h"

// @retail 0x30b620
void __cdecl physlib_query_volume_free_block(s_physlib_block_header *object)
{
	physlib_allocator()->release(object, object->allocation_size, k_physlib_volume_allocation_tag);
}

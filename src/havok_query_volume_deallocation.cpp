// @flags /O2 /GL-
// This is the original operator delete for query volumes. HAVOK_REFERENCED_NEW defines it for the volume classes.
// It returns the block to the allocator with tag 0x2c and the size recorded four bytes into the object.

#include "physics_allocator.h"
#include "observed_query_volume.h"

// @retail 0x30b620
void __cdecl havok_query_volume_free_block(s_havok_block_header *object)
{
	havok_allocator()->release(object, object->allocation_size, k_havok_volume_allocation_tag);
}

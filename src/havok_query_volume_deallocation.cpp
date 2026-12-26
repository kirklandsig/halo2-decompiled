// @flags /O2 /GL-
// Havok returns query volume storage to the allocator with tag 0x2c and the block size
// recorded four bytes into the object.

#include "physics_allocator.h"
#include "observed_query_volume.h"

struct s_havok_volume_allocation_header
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// @retail 0x30b620
void __cdecl havok_query_volume_free_block(s_havok_volume_allocation_header *object)
{
	havok_allocator()->release(object, object->allocation_size, k_havok_volume_allocation_tag);
}

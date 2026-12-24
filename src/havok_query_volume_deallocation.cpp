// @flags /O2 /GL-
// Havok (third-party physics library): giving a reference-counted object's
// block back to the allocator, with the size the object keeps at +4.
#include "physics_allocator.h"

struct s_havok_volume_allocation_header
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// Returns a query volume block to the allocator using its recorded allocation size.
// @retail 0x30b620
void __cdecl havok_query_volume_free_block(s_havok_volume_allocation_header *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x2c);
}

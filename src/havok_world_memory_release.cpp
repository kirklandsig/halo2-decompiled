// @flags /O2 /GL-
// Havok (third-party physics library): giving a reference-counted object's
// block back to the allocator, with the size the object keeps at +4.
#include "physics_allocator.h"

struct s_havok_world_allocation
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// Returns the world block to the allocator using the size recorded on the object.
// @retail 0x311120
void __cdecl havok_world_free_storage(s_havok_world_allocation *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x2a);
}

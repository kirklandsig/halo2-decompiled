// @flags /O2 /GL-
// Havok (third-party physics library): giving a reference-counted object's
// block back to the allocator, with the size the object keeps at +4.
#include "physics_allocator.h"

struct s_havok_motion_allocation
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// Frees a motion object using the allocation size stored in its header.
// @retail 0x3114b0
void __cdecl havok_motion_free_storage(s_havok_motion_allocation *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x29);
}

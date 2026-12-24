// @flags /O2 /GL-
// Motion objects record their allocation size at offset 4 so the allocator can reclaim the whole block.
#include "physics_allocator.h"

struct s_havok_motion_allocation
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// Deletion uses the same allocation tag (0x29) as creation.
// @retail 0x3114b0
void __cdecl havok_motion_free_storage(s_havok_motion_allocation *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x29);
}

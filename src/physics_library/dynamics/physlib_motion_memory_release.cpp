// @flags /O2 /GL-
// Motion objects record their allocation size at offset 4 so the allocator can reclaim the whole block.
#include "physics_allocator.h"

enum
{
	_allocation_tag_motion = 0x29
};

// Returns a motion object's storage to the physics allocator using its recorded size and allocation tag.
// @retail 0x3114b0
void __cdecl physlib_motion_free_storage(s_physlib_block_header *object)
{
	physlib_allocator()->release(object, object->allocation_size, _allocation_tag_motion);
}

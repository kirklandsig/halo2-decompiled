// @flags /O2 /GL-
// If construction of a Havok type descriptor fails, its block goes back to the allocator with tag 0x19.
// The allocator needs the block size in bytes stored at offset 4.
#include "physics_allocator.h"

struct s_havok_type_descriptor_block
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// @retail 0x2da050
void __cdecl havok_type_descriptor_free_block(s_havok_type_descriptor_block *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x19);
}

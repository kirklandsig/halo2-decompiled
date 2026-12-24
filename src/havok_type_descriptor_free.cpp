// @flags /O2 /GL-
// Havok (third-party physics library): giving a reference-counted object's
// block back to the allocator, with the size the object keeps at +4.
#include "physics_allocator.h"

struct s_havok_type_descriptor_block
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// Gives the block of a type descriptor back to the allocator, with the size it keeps.
// @retail 0x2da050
void __cdecl havok_type_descriptor_free_block(s_havok_type_descriptor_block *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x19);
}

// @flags /O2 /Gr
// Freeing the property list in the description of a physics object. Havok is a third-party physics library.
#include "base_definitions.h"
#include "globals.h"

struct s_havok_body_property_storage
{
	byte field_0[0xc];
	void *properties;
	long field_10;
	dword property_capacity_and_flags;
	void havok_body_properties_release();
};

// Frees the array only when the description owns it, which a clear high bit of the capacity shows. A
// property takes 8 bytes. The slot that is named allocate releases a block in this allocator.
// @retail 0x1c3d00
void s_havok_body_property_storage::havok_body_properties_release()
{
	dword capacity_and_flags = property_capacity_and_flags;
	if (!(capacity_and_flags & 0x80000000))
	{
		c_allocator *allocator = g_havok_memory_allocator;
		long property_block = (long)properties;
		allocator->allocate(property_block, (capacity_and_flags & 0x7fffffff) * 8, 0x12);
	}
}

// @flags /O2 /Gr
#include "base_definitions.h"
#include "globals.h"

struct s_havok_body_property_storage
{
	byte field_0[0xc];
	void *field_c;
	long field_10;
	dword field_14;
	void havok_body_properties_release();
};

// Frees the property array of a physics object description only when the description owns it.
// @retail 0x1c3d00
void s_havok_body_property_storage::havok_body_properties_release()
{
	dword local_0 = field_14;
	if (!(local_0 & 0x80000000))
	{
		c_allocator *local_1 = g_havok_memory_allocator;
		long local_2 = (long)field_c;
		local_1->allocate(local_2, (local_0 & 0x7fffffff) * 8, 0x12);
	}
}

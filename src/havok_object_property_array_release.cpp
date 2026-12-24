// @flags /O2 /GL-
// Physics objects release their arrays of 8-byte properties unless the high bit of the capacity marks
// the storage as externally owned.
#include "physics_allocator.h"
#include "havok_shape_owner.h"

// @retail 0x30d130
void c_havok_object_property_array::release()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 8, 0x12);
	}
}

// @flags /O2 /GL-
// Physics objects release their arrays of 8-byte properties unless the high bit of the capacity marks
// the storage as externally owned. The array fields stay unchanged.
#include "physics_allocator.h"
#include "havok_shape_owner.h"

// @retail 0x30d130
void c_havok_object_property_array::release()
{
	if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
	{
		havok_allocator()->release(data,
			(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_description_property), k_havok_array_block_tag);
	}
}

// @flags /O2 /GL-
// Physics objects release their arrays of 8-byte properties unless the high bit of the capacity marks
// the storage as externally owned. The array fields stay unchanged.
#include "physics_allocator.h"
#include "physlib_shape_owner.h"

// @retail 0x30d130
void c_physlib_object_property_array::release()
{
	if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
	{
		physlib_allocator()->release(data,
			(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_description_property), k_physlib_array_block_tag);
	}
}

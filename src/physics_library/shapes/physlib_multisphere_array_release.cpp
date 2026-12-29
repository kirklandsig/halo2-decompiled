// @flags /O2 /GL-
// A sphere set description owns its array of 16-byte sphere records unless the high bit of
// the capacity is set. Only owned storage goes back to the physics allocator.

#include "physlib_multisphere_description_cleanup.h"
#include "physics_allocator.h"
#include "physlib_referenced_objects.h"

#define k_physlib_sphere_record_size 16

// @retail 0x2fc610
void c_physlib_multisphere_array_owner::release()
{
	if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
	{
		physlib_allocator()->release(data,
			(capacity_and_flags & k_physlib_array_capacity_mask) * k_physlib_sphere_record_size,
			k_physlib_array_block_tag);
	}
}

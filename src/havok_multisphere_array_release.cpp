// @flags /O2 /GL-
// A sphere set description owns its array of 16-byte sphere records unless the high bit of
// the capacity is set. Only owned storage goes back to the physics allocator.

#include "physics_allocator.h"

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_havok_sphere_record_size 16

enum
{
	_havok_allocation_tag_array = 0x12
};

class c_havok_multisphere_array_owner
{
public:
	long field_0;
	void *data;
	long size;
	unsigned long capacity;

	void release();
};

// @retail 0x2fc610
void c_havok_multisphere_array_owner::release()
{
	if ((capacity & k_havok_array_unowned_flag) == 0)
	{
		havok_allocator()->release(data,
			(capacity & k_havok_array_capacity_mask) * k_havok_sphere_record_size, _havok_allocation_tag_array);
	}
}

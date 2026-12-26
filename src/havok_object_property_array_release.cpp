// @flags /O2 /GL-
// Physics objects release their arrays of 8-byte properties unless the high bit of the capacity marks
// the storage as externally owned.
#include "physics_allocator.h"
#include "havok_shape_owner.h"

enum
{
	_havok_memory_class_array = 0x12
};

#define k_havok_array_external_storage_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff

// @retail 0x30d130
void c_havok_object_property_array::release()
{
	if ((capacity & k_havok_array_external_storage_flag) == 0)
	{
		havok_allocator()->release(data,
			(capacity & k_havok_array_capacity_mask) * sizeof(s_havok_world_object_property), _havok_memory_class_array);
	}
}

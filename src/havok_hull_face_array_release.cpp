// @flags /O2 /GL-
// The hull releases its array of 80-byte faces only when it owns the storage.
// A set high bit in the capacity marks storage owned elsewhere.

#include "physics_allocator.h"

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_havok_hull_face_size 80

enum
{
	_havok_allocation_tag_array = 0x12
};

class c_havok_hull_face_buffer
{
public:
	void *data;
	long size;
	unsigned long capacity;

	void release();
};

// The destructor of s_havok_hull_face_allocation performs the same cleanup.
void c_havok_hull_face_buffer::release()
{
	if ((capacity & k_havok_array_unowned_flag) == 0)
	{
		havok_allocator()->release(data,
			(capacity & k_havok_array_capacity_mask) * k_havok_hull_face_size, _havok_allocation_tag_array);
	}
}

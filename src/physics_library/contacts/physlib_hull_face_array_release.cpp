// @flags /O2 /GL-
// This helper releases an owned array of 80-byte faces. No caller appears in the source.
// The penetration hull frees its faces in physlib_hull_storage_release.cpp.
// A set high bit in the capacity marks storage owned elsewhere.

#include "physics_allocator.h"
#include "physlib_referenced_objects.h"
#include "physlib_penetration_hull.h"

class c_physlib_hull_face_buffer
{
public:
	void *data;
	long size;
	unsigned long capacity;

	void release();
};

// Releases the face array if the hull owns its storage.
// The destructor of s_physlib_hull_face_allocation performs the same cleanup.
void c_physlib_hull_face_buffer::release()
{
	if ((capacity & k_physlib_array_unowned_flag) == 0)
	{
		physlib_allocator()->release(data,
			(capacity & k_physlib_array_capacity_mask) * (int)sizeof(s_physlib_penetration_hull_face), k_physlib_array_block_tag);
	}
}

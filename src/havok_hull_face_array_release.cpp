// @flags /O2 /GL-
// This helper releases an owned array of 80-byte faces. No caller appears in the source.
// The penetration hull frees its faces in havok_hull_storage_release.cpp.
// A set high bit in the capacity marks storage owned elsewhere.

#include "physics_allocator.h"
#include "havok_referenced_objects.h"
#include "havok_penetration_hull.h"

class c_havok_hull_face_buffer
{
public:
	void *data;
	long size;
	unsigned long capacity;

	void release();
};

// Releases the face array if the hull owns its storage.
// The destructor of s_havok_hull_face_allocation performs the same cleanup.
void c_havok_hull_face_buffer::release()
{
	if ((capacity & k_havok_array_unowned_flag) == 0)
	{
		havok_allocator()->release(data,
			(capacity & k_havok_array_capacity_mask) * (int)sizeof(s_havok_penetration_hull_face), k_havok_array_block_tag);
	}
}

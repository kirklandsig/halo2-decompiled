// @flags /O2 /GL-
// The hull releases its array of 80-byte faces only when it owns the storage.
// A set high bit in the capacity marks storage owned elsewhere.

#include "physics_allocator.h"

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
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 80, 0x12);
	}
}

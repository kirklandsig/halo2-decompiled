// @flags /O2 /GL-
// Havok (third-party physics library): an array of 80-byte entries giving
// its storage back unless the top bit of its capacity is set.
#include "physics_allocator.h"

class c_havok_hull_face_buffer
{
public:
	void *data;
	long size;
	unsigned long capacity;

	void release();
};

// The linked 80-byte array cleanup is the s_havok_hull_face_allocation destructor.
void c_havok_hull_face_buffer::release()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 80, 0x12);
	}
}

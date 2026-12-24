// @flags /O2 /GL-
// A sphere set description owns its array of 16-byte sphere records unless the high bit of
// the capacity is set. Only owned storage goes back to the physics allocator.

#include "physics_allocator.h"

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
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 16, 0x12);
	}
}

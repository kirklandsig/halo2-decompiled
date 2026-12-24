// @flags /O2 /GL-
// Havok (third-party physics library): an array of 16-byte entries giving
// its storage back unless the top bit of its capacity is set.
#ifndef HULL_ARRAY_309960_INLINE
#define HULL_ARRAY_309960_INLINE
#include "allocated_hull_shape.h"
#include "physics_allocator.h"

// Stores the copied hull planes and tracks their count, capacity and ownership.
// @retail 0x309960
inline s_havok_hull_plane_array::~s_havok_hull_plane_array()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 16, 0x12);
	}
}
#endif

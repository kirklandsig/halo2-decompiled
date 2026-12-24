// @flags /O2 /GL-
// Havok (third-party physics library): an array of 48-byte entries giving
// its storage back unless the top bit of its capacity is set.
#ifndef HULL_ARRAY_316DA0_INLINE
#define HULL_ARRAY_316DA0_INLINE
#include "allocated_hull_shape.h"
#include "physics_allocator.h"

// Manages packed vertex blocks with space for three blocks inside the hull.
// @retail 0x316da0
inline s_havok_hull_vertex_array::~s_havok_hull_vertex_array()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 48, 0x12);
	}
}
#endif

// @flags /O2 /GL-
// Havok (third-party physics library): an array of 48-byte entries giving
// its storage back unless the top bit of its capacity is set.
#ifndef HULL_ARRAY_316DA0_INLINE
#define HULL_ARRAY_316DA0_INLINE
#include "allocated_hull_shape.h"
#include "physics_allocator.h"

// @retail 0x316da0
inline blocks_2fdaa0::~blocks_2fdaa0()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 48, 0x12);
	}
}
#endif

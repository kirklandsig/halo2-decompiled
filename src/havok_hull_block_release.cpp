// @flags /O2 /GL-
// The hull stores three 48-byte vertex blocks inline. The high capacity bit prevents the
// destructor from freeing storage the array does not own.

#ifndef HAVOK_HULL_BLOCK_RELEASE_INLINE
#define HAVOK_HULL_BLOCK_RELEASE_INLINE
#include "allocated_hull_shape.h"
#include "physics_allocator.h"

// @retail 0x316da0
inline s_havok_hull_vertex_array::~s_havok_hull_vertex_array()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 48, 0x12);
	}
}
#endif

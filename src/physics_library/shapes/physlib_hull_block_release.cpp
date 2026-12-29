// @flags /O2 /GL-
// The hull stores three 48-byte vertex blocks inline. The high capacity bit prevents the
// destructor from freeing storage the array does not own.

#ifndef PHYSLIB_HULL_BLOCK_RELEASE_INLINE
#define PHYSLIB_HULL_BLOCK_RELEASE_INLINE
#include "allocated_hull_shape.h"
#include "physics_allocator.h"

// @retail 0x316da0
inline s_physlib_hull_vertex_array::~s_physlib_hull_vertex_array()
{
	if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
	{
		physlib_allocator()->release(data,
			(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_hull_point_block), k_physlib_array_block_tag);
	}
}
#endif

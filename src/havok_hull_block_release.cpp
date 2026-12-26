// @flags /O2 /GL-
// The hull stores three 48-byte vertex blocks inline. The high capacity bit prevents the
// destructor from freeing storage the array does not own.

#ifndef HAVOK_HULL_BLOCK_RELEASE_INLINE
#define HAVOK_HULL_BLOCK_RELEASE_INLINE
#include "allocated_hull_shape.h"
#include "physics_allocator.h"

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff

enum
{
	_havok_allocation_tag_array = 0x12
};

// @retail 0x316da0
inline s_havok_hull_vertex_array::~s_havok_hull_vertex_array()
{
	if ((capacity & k_havok_array_unowned_flag) == 0)
	{
		havok_allocator()->release(data, (capacity & k_havok_array_capacity_mask) * sizeof(s_havok_hull_point_block), _havok_allocation_tag_array);
	}
}
#endif

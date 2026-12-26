// @flags /O2 /GL-
// The hull releases its copied planes in 16-byte units. A set high bit in the capacity means
// the array does not own the storage.
#ifndef HAVOK_HULL_PLANE_STORAGE_RELEASE_INLINE
#define HAVOK_HULL_PLANE_STORAGE_RELEASE_INLINE
#include "allocated_hull_shape.h"
#include "physics_allocator.h"

// @retail 0x309960
inline s_havok_hull_plane_array::~s_havok_hull_plane_array()
{
	if ((capacity & k_havok_array_unowned_flag) == 0)
	{
		havok_allocator()->release(data, (capacity & k_havok_array_capacity_mask) * (long)sizeof(__m128), _havok_allocation_tag_array);
	}
}
#endif

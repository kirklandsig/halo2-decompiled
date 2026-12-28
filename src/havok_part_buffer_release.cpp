// @flags /O2 /GL-
// Releases the array of buffers used to build child shapes unless the high bit of capacity_and_flags
// (k_havok_array_unowned_flag) marks borrowed storage.
// havok_weld_shape_arrays.h includes this file to give its users the inline destructor.
#ifndef HAVOK_PART_BUFFER_RELEASE_INLINE
#define HAVOK_PART_BUFFER_RELEASE_INLINE
#include "havok_weld_shape_arrays.h"
#include "physics_allocator.h"
#include "havok_referenced_objects.h"

// Releases the buffer if the array owns it. The allocation covers 256 bytes for each
// reserved entry, including entries the array has yet to use.
// @retail 0x2f9b10
inline s_havok_part_buffer_array::~s_havok_part_buffer_array()
{
	if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
	{
		havok_allocator()->release(data, (capacity_and_flags & k_havok_array_capacity_mask) * k_havok_part_buffer_size,
			k_havok_array_block_tag);
	}
}
#endif

// @flags /O2 /GL-
// This array owns the buffers used to build child shapes unless the high capacity bit is set.
#ifndef HAVOK_PART_BUFFER_RELEASE_INLINE
#define HAVOK_PART_BUFFER_RELEASE_INLINE
#include "stack_array_storage.h"
#include "physics_allocator.h"

// Each reserved entry takes 256 bytes, including entries the array has yet to use.
// @retail 0x2f9b10
inline s_havok_part_buffer_array::~s_havok_part_buffer_array()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 0x100, 0x12);
	}
}
#endif

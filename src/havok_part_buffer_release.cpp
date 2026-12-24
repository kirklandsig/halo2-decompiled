// @flags /O2 /GL-
// Havok (third-party physics library): an array of 0x100-byte entries giving
// its storage back unless the top bit of its capacity is set.
#ifndef ARRAY_RELEASE_2F9B10_INLINE
#define ARRAY_RELEASE_2F9B10_INLINE
#include "stack_array_storage.h"
#include "physics_allocator.h"

// Tracks storage and ownership for the buffers used to construct child shapes.
// @retail 0x2f9b10
inline s_havok_part_buffer_array::~s_havok_part_buffer_array()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 0x100, 0x12);
	}
}
#endif

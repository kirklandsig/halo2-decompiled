// @flags /O2 /GL-
// The convex welder's array has room for four 128-byte entries. A set high bit in the
// capacity tells the destructor to leave this built-in storage alone.
#ifndef HAVOK_WELD_ARRAY_RELEASE_INLINE
#define HAVOK_WELD_ARRAY_RELEASE_INLINE
#include "welded_contact_entries.h"
#include "physics_allocator.h"
#include "havok_referenced_objects.h"

// The allocator takes the size of the whole block, including unused slots, and its allocation tag 0x12.
// @retail 0x2f9ef0
inline s_havok_inline_weld_array::~s_havok_inline_weld_array()
{
	if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
	{
		havok_allocator()->release(data, (capacity_and_flags & k_havok_array_capacity_mask) * 0x80, k_havok_array_block_tag);
	}
}
#endif

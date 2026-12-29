// @flags /O2 /GL-
// Releases the allocated block of the convex welder's contact array (welding drops contacts hidden
// by other convex parts). The array has room for four 128-byte entries. A set high bit in the
// capacity tells the destructor to leave this built-in storage alone.
// welded_contact_entries.h includes this file for the inline destructor.
#ifndef PHYSLIB_WELD_ARRAY_RELEASE_INLINE
#define PHYSLIB_WELD_ARRAY_RELEASE_INLINE
#include "welded_contact_entries.h"
#include "physics_allocator.h"
#include "physlib_referenced_objects.h"

// Releases the allocated block if the array has grown beyond its built-in storage.
// The allocator takes the size of the whole block, including unused slots, and its allocation tag 0x12.
// @retail 0x2f9ef0
inline s_physlib_inline_weld_array::~s_physlib_inline_weld_array()
{
	if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
	{
		physlib_allocator()->release(data, (capacity_and_flags & k_physlib_array_capacity_mask) *
			(long)sizeof(s_physlib_weld_entry_block), k_physlib_array_block_tag);
	}
}
#endif

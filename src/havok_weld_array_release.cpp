// @flags /O2 /GL-
// Havok (third-party physics library): an array of 0x80-byte entries giving
// its storage back unless the top bit of its capacity is set.
#ifndef ARRAY_RELEASE_2F9EF0_INLINE
#define ARRAY_RELEASE_2F9EF0_INLINE
#include "welded_contact_entries.h"
#include "physics_allocator.h"

// Stores four welding entries locally and frees any extra storage it owns.
// @retail 0x2f9ef0
inline s_havok_inline_weld_array::~s_havok_inline_weld_array()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 0x80, 0x12);
	}
}
#endif

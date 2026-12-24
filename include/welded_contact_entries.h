// Havok (third-party physics library): a growing array of the contacts that the convex welder collects, with
// room for four of them in place.
#ifndef WELDED_CONTACT_ENTRIES_H
#define WELDED_CONTACT_ENTRIES_H

#include "havok_weld_entry.h"
#include "havok_growable_array.h"

struct s_havok_weld_candidate;
ELEMENTS_2D91D0_ALIGNED(s_havok_welds, s_havok_weld_entry_block);

class c_havok_weld_entry_array
{
public:
	// Entries are appended as blocks of 0x80 bytes and read as candidates; both views share the array.
	union
	{
		s_havok_welds blocks;
		struct
		{
			s_havok_weld_candidate *data;
			long size;
			union { unsigned long capacity_and_flags; unsigned long capacity; };
		};
	};

	s_havok_weld_entry_block *havok_weld_entry_append();
};

// The array with its entries held in place while there are four or fewer. The storage is raw, so the entries
// are not constructed. The top bit of the capacity marks storage that the array must not free.
struct s_havok_inline_weld_array : c_havok_weld_entry_array
{
	__declspec(align(16)) float storage[4 * 0x80 / sizeof(float)];

	s_havok_inline_weld_array()
	{
		data = (s_havok_weld_candidate *)storage;
		size = 0;
		capacity_and_flags = 0x80000004;
	}
	~s_havok_inline_weld_array();
};

typedef char assert_welded_block_stride[sizeof(s_havok_weld_entry_block) == 0x80 ? 1 : -1];
#include "../src/havok_weld_array_release.cpp"
#endif

#ifndef WELDED_CONTACT_ENTRIES_H
#define WELDED_CONTACT_ENTRIES_H

#include "havok_weld_entry.h"
#include "havok_growable_array.h"

struct s_havok_weld_candidate;
ELEMENTS_2D91D0_ALIGNED(s_havok_welds, s_havok_weld_entry_block);
class c_havok_weld_entry_array
{
public:
	// The array appends a raw 0x80-byte block and the solver reads its contact fields.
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

// the entries, held in place while there are four or fewer (raw storage: the
// entries are not constructed)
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

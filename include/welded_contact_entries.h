/* The array of contacts that Havok's convex welder works on. Welding compares the contacts of one body with
   the convex parts of another and drops those that other parts hide. The array has one entry for each part
   tested. Even a miss needs an entry to refresh the part's old contacts. The first four entries fit inside
   the array itself. */

#ifndef WELDED_CONTACT_ENTRIES_H
#define WELDED_CONTACT_ENTRIES_H

#include "havok_weld_entry.h"
#include "havok_growable_array.h"
#include "layout_checks.h"

enum { k_havok_weld_inline_count = 4 };
/* The unowned high bit (k_havok_array_unowned_flag) and k_havok_weld_inline_count share one word. */
#define k_havok_weld_inline_capacity_and_flags 0x80000004

struct s_havok_weld_candidate;
HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_welds, s_havok_weld_entry_block);

/* Two views of the same entries: the welder appends each one as a block of plain words (blocks) and reads it
   back as a candidate with typed fields (data) when it compares the contacts. */
class c_havok_weld_entry_array
{
public:
	union
	{
		s_havok_welds blocks;
		struct
		{
			s_havok_weld_candidate *data;
			long size;
			unsigned long capacity_and_flags;
		};
	};

	/* Adds an entry with can_be_hidden and has_contact clear and returns its address. Another append can move the
	   array. */
	s_havok_weld_entry_block *havok_weld_entry_append();
};

/* The welder's array with its built-in room for four entries. The entries are constructed one by one as they
   are appended. The high capacity bit keeps the destructor from freeing the built-in storage. */
struct s_havok_inline_weld_array : c_havok_weld_entry_array
{
	__declspec(align(16)) float storage[
		k_havok_weld_inline_count * sizeof(s_havok_weld_entry_block) / sizeof(float)];

	s_havok_inline_weld_array()
	{
		data = (s_havok_weld_candidate *)storage;
		size = 0;
		capacity_and_flags = k_havok_weld_inline_capacity_and_flags;
	}

	~s_havok_inline_weld_array();
};

CHECK_SIZE(s_havok_weld_entry_block, 0x80);

/* Defines the inline destructor of s_havok_inline_weld_array. */
#include "../src/havok_weld_array_release.cpp"
#endif

// @flags /O2 /GL-
// The convex welder reserves an entry for each convex part it tests, even when the
// part's agent finds no contact.
#include "welded_contact_entries.h"
#if GAME_BUILD
#include <string.h>
#endif

// The new entry starts with both flags clear. Only the PC build also initializes the separation.
struct s_havok_blank_weld_entry
{
	__m128 unknown0[7];
	long unknown70[3];
	bool can_be_culled;
	bool has_contact;
};

// The caller fills in the part and contact data in the returned slot. A later append can move the array.
// @retail 0x2f9e80
s_havok_weld_entry_block *c_havok_weld_entry_array::havok_weld_entry_append()
{
	s_havok_blank_weld_entry blank;
	blank.has_contact = false;
	blank.can_be_culled = false;
#if GAME_BUILD
	// The copy reads every field. A missed contact sorts with zero separation.
	memset(&blank, 0, sizeof(blank));
#endif
	// The explicit constructor call builds the entry in place to match the original's code.
	blocks.next_slot().s_havok_weld_entry_block::s_havok_weld_entry_block((s_havok_weld_entry_block const &)blank);
	return &blocks.data[blocks.size - 1];
}

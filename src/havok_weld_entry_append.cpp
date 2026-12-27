// @flags /O2 /GL-
// The convex welder reserves an entry for each convex part it tests, even when the
// part's agent finds no contact.
#include "welded_contact_entries.h"
#include "port_differences.h"
#include <string.h>

// The new entry starts with both flags clear. The PC version also clears the rest of the entry.
struct s_havok_blank_weld_entry
{
	__m128 contact_and_surface[7];
	long agent;
	long child_geometry;
	long shape_key;
	bool is_weldable;
	bool has_contact;
};

CHECK_SIZE(s_havok_blank_weld_entry, sizeof(s_havok_weld_entry_block));
CHECK_OFFSET(s_havok_blank_weld_entry, agent, 0x70);
CHECK_OFFSET(s_havok_blank_weld_entry, is_weldable, 0x7c);

// Appends a slot for one part and returns its address.
// The caller fills in the part and contact data in the returned slot. A later append can move the array.
// @retail 0x2f9e80
s_havok_weld_entry_block *c_havok_weld_entry_array::havok_weld_entry_append()
{
	s_havok_blank_weld_entry blank;
	blank.has_contact = false;
	blank.is_weldable = false;
	// The copy reads every field. On a miss the original leaves the separation unset.
	// The PC version clears the entry so a miss sorts with zero separation.
	PORT_ONLY(memset(&blank, 0, sizeof(blank));)
	// The explicit constructor call builds the entry in place to match the original's code.
	blocks.next_slot().s_havok_weld_entry_block::s_havok_weld_entry_block((s_havok_weld_entry_block const &)blank);
	return &blocks.data[blocks.size - 1];
}

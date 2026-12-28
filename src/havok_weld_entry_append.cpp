// @flags /O2 /GL-
// Reserves an entry for each convex part whose contacts the welder checks.
// The welder discards contacts hidden by neighboring parts. Even when a part's agent
// finds no new contact, the welder needs the entry to refresh that part's old contacts.
#include "welded_contact_entries.h"
#include "port_differences.h"
#include <string.h>

// The new entry starts with both flags clear. The PC version also clears the rest of the entry.
// The seven vectors cover the contact and surface fields of s_havok_weld_candidate.
// The contact occupies five vectors, including its two scalars and padding. The surface occupies two.
struct s_havok_blank_weld_entry
{
	__m128 contact_and_surface[(sizeof(s_havok_convex_part_contact) + sizeof(s_havok_weld_surface)) / sizeof(__m128)];
	long agent;
	long child_geometry;
	long shape_key;
	bool can_be_hidden;
	bool has_contact;
};

CHECK_SIZE(s_havok_blank_weld_entry, sizeof(s_havok_weld_entry_block));
CHECK_OFFSET(s_havok_blank_weld_entry, agent, 0x70);
CHECK_OFFSET(s_havok_blank_weld_entry, can_be_hidden, 0x7c);

// Appends a slot for one part and returns its address.
// The caller fills in the part and contact data in the returned slot. A later append can move the array.
// @retail 0x2f9e80
s_havok_weld_entry_block *c_havok_weld_entry_array::havok_weld_entry_append()
{
	s_havok_blank_weld_entry blank;
	blank.has_contact = false;
	blank.can_be_hidden = false;
	// The copy reads every field. On a miss the original leaves the separation unset.
	// The PC version clears the entry so a miss sorts with zero separation.
	PORT_ONLY(memset(&blank, 0, sizeof(blank));)
	// The explicit constructor call builds the entry in place to match the original's code.
	blocks.next_slot().s_havok_weld_entry_block::s_havok_weld_entry_block((s_havok_weld_entry_block const &)blank);
	return &blocks.data[blocks.size - 1];
}

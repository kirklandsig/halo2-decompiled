// @flags /O2 /GL-
// Havok (third-party physics library): appends a block to an array, copied
// from a blank one whose two flags are clear, and returns it.
#include "welded_contact_entries.h"

// a block's layout with only its flags set; the rest is copied as it is
struct s_havok_blank_weld_entry
{
	__m128 unknown0[7];
	long unknown70[3];
	bool can_be_culled;
	bool has_contact;
};

// Appends a welding candidate with both flags clear and returns the new entry.
// @retail 0x2f9e80
s_havok_weld_entry_block *c_havok_weld_entry_array::havok_weld_entry_append()
{
	s_havok_blank_weld_entry blank;
	blank.has_contact = false;
	blank.can_be_culled = false;
#if GAME_BUILD
	// havok_convex_welder_update_contacts orders the contacts by their distances and reads
	// this one too, of a part that has no contact. On the console the place holds
	// the zero that the search before it began with; another compiler leaves an
	// address there or a value that is no number, and such a contact stays first.
	blank.unknown0[2].m128_f32[0] = 0.0f;
#endif
	// constructs the new slot in place (the compiler's explicit constructor call)
	blocks.next_slot().s_havok_weld_entry_block::s_havok_weld_entry_block((s_havok_weld_entry_block const &)blank);
	return &blocks.data[blocks.size - 1];
}

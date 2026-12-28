// @flags /O2 /GL-
// Havok (third-party physics library): removes contacts from a box pair's contact manifold and initializes
// an empty one. A manifold stores up to eight contacts. Removing a contact leaves the others packed together
// so the next search can reuse the last slot.
#include "havok_box_manifold.h"

// Removes one contact. The last entry moves into the gap, and is_full is cleared so the pair can gain contacts again.
// The caller adjusts face_contact_count when removing a face contact. The body arguments are unused.
// @retail 0x308180
void c_havok_box_contact_manifold::remove(int index, long first_body, long second_body)
{
	s_havok_box_manifold_entry *last = &entries[count - 1];
	is_full = false;
	entries[index] = *last;
	count--;
}

// Starts an empty manifold. The two normals, has_second_normal and the feature words of the entries stay unset.
// havok_box_is_normal_stale clears has_second_normal while the manifold has fewer than two contacts.
// The eight ids are cleared one after another without a loop to match the original's code.
// @retail 0x3081b0
c_havok_box_contact_manifold::c_havok_box_contact_manifold()
{
	s_havok_box_manifold_entry *entry = entries;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	count = 0;
	face_contact_count = 0;
	is_full = false;
}

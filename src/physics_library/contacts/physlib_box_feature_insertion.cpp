// @flags /O2 /GL-
// Adds the key of a contact to the manifold of a pair of boxes, which holds at most eight.
#include "physlib_box_manifold_entry.h"

// Appends a feature pair and returns its index, or -1 for a duplicate or a full manifold. The two bodies are
// not used. The caller updates face_contact_count for a face contact.
// @retail 0x308200
int c_physlib_box_feature_set::physlib_box_insert_feature_pair(long first_body, long second_body, const s_physlib_box_feature_entry *entry)
{
	int index = count;
	if (index > k_physlib_box_manifold_capacity)
	{
		return -1;
	}
	if (!contains((const s_physlib_box_feature_pair *)entry).value && index < k_physlib_box_manifold_capacity)
	{
		entries[index] = *entry;
		count++;
		return index;
	}
	return -1;
}

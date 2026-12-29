/* A box manifold holds the contacts saved for a pair of boxes. Each contact takes three
   words. Two identify the features that touch and the third holds the contact ID.
   Lookup, insertion and the test for a complete manifold use different views of these
   same entries. The whole record is c_physlib_box_contact_manifold in physlib_box_manifold.h.
   Its first 0x20 bytes are the two saved normals, which the views here skip. */

#ifndef PHYSLIB_BOX_MANIFOLD_ENTRY_H
#define PHYSLIB_BOX_MANIFOLD_ENTRY_H

#include "layout_checks.h"

enum
{
	k_physlib_box_manifold_capacity = 8,
	k_physlib_box_complete_face_contacts = 4,
	k_physlib_box_first_face_axis_last = 2,
	k_physlib_box_second_face_axis_last = 5,
	k_physlib_box_normal_cache_min_contacts = 2
};

#define k_physlib_box_second_face_axis_base 3
/* The parts of the two feature words of s_physlib_box_manifold_entry. A corner's bits, left where they are, give the
   offset in bytes of its row in g_physlib_box_contact_sign_table (physlib_box_corners.h). */
#define k_physlib_box_edge_axis_mask 0xf
#define k_physlib_box_corner_bit_shift 4
#define k_physlib_box_corner_row_offset_mask 0xf0

/* For a corner touching a face, face_axis_or_first_edge gives the face axis (0 to 2 on the first box, 3 to 5
   on the second). Bits 4 to 6 of corner_or_edge select the other box's corner. Bit 11 is set when the offset
   from the first center to the second is negative along the face axis. For two edges, bit 14 (0x4000) of
   face_axis_or_first_edge is set. Each word then gives its box's edge axis in bits 0 to 3 and the corner where
   the edge starts in bits 4 to 6. */
struct s_physlib_box_manifold_entry
{
	unsigned short face_axis_or_first_edge;
	unsigned short corner_or_edge;
	unsigned short contact_id;
};

enum e_physlib_box_axis
{
	_physlib_box_axis_x = 0,
	_physlib_box_axis_y = 1,
	_physlib_box_axis_z = 2
};

// A lookup compares only the two features. Insertion copies all three words of the key.
struct s_physlib_box_feature_pair
{
	unsigned short face_axis_or_first_edge;
	unsigned short corner_or_edge;
};

struct s_physlib_box_feature_entry
{
	unsigned short face_axis_or_first_edge;
	unsigned short corner_or_edge;
	unsigned short contact_id;
};

CHECK_SIZE(s_physlib_box_feature_pair, 0x4);
CHECK_SIZE(s_physlib_box_feature_entry, 0x6);
CHECK_OFFSET(s_physlib_box_feature_entry, contact_id, 0x4);

// The answer of contains below and of physlib_box_find_edge_contact in physlib_box_contact_candidate.h.
struct s_physlib_box_feature_result
{
	bool value;

	s_physlib_box_feature_result(bool value_)
	{
		value = value_;
	}

	bool is_set() const { return value; }
};

CHECK_SIZE(s_physlib_box_feature_result, 0x1);

// Looks up and adds pairs of features. physlib_box_insert_feature_pair returns the index of the new entry, or -1
// for a duplicate or when all eight slots are occupied. The caller updates face_contact_count for a face contact.
class c_physlib_box_feature_set
{
public:
	char saved_normals[0x20];
	s_physlib_box_feature_entry entries[k_physlib_box_manifold_capacity];
	long face_contact_count;
	int count;

	s_physlib_box_feature_result contains(const s_physlib_box_feature_pair *pair) const;
	int physlib_box_insert_feature_pair(long first_body, long second_body, const s_physlib_box_feature_entry *entry);
};

CHECK_OFFSET(c_physlib_box_feature_set, entries, 0x20);
CHECK_OFFSET(c_physlib_box_feature_set, face_contact_count, 0x50);
CHECK_OFFSET(c_physlib_box_feature_set, count, 0x54);
CHECK_SIZE(c_physlib_box_feature_set, 0x58);

// The key of a contact that the search builds, with the two feature words of s_physlib_box_manifold_entry.
// The contact manager supplies id when it accepts the contact.
struct s_physlib_box_feature_key
{
	unsigned short face_axis_or_first_edge;
	unsigned short corner_or_edge;
	unsigned short id;
};

CHECK_SIZE(s_physlib_box_feature_key, 0x6);
CHECK_OFFSET(s_physlib_box_feature_key, corner_or_edge, 0x2);
CHECK_OFFSET(s_physlib_box_feature_key, id, 0x4);

// The search reads the same entries as c_physlib_box_feature_set.
// full means the search has enough contacts, even if some of the eight entries are free.
// Four face contacts suffice. With at least three contacts, the search also has enough
// if no edge of either box has exactly one contact counted against it.
class c_physlib_box_feature_table
{
public:
	char saved_normals[0x20];
	s_physlib_box_feature_key keys[k_physlib_box_manifold_capacity];
	long face_contact_count;
	int count;
	bool full;
};

CHECK_OFFSET(c_physlib_box_feature_table, keys, 0x20);
CHECK_OFFSET(c_physlib_box_feature_table, face_contact_count, 0x50);
CHECK_OFFSET(c_physlib_box_feature_table, count, 0x54);
CHECK_OFFSET(c_physlib_box_feature_table, full, 0x58);
CHECK_SIZE(c_physlib_box_feature_table, 0x5c);

class c_physlib_box_coverage_manifold;

class c_physlib_box_manifold_completion
{
public:
	/* Sets or clears full as described at c_physlib_box_feature_table above. Fewer than three contacts
	   leave it unchanged. The completion test calls this flag done.
	   Each mask selects the axis closest to the contact normal on its box (0x10 for x, 0x20 for y,
	   0x40 for z). */
	void physlib_box_check_manifold_completion(c_physlib_box_coverage_manifold *manifold,
		long first_face_axis_mask, long second_face_axis_mask);
};

#endif

/* A box manifold holds the contacts saved for a pair of boxes. Each contact takes three
   words. Two identify the features that touch and the third holds the contact ID.
   Lookup, insertion and the test for a complete manifold use different views of these
   same entries. */

#ifndef HAVOK_BOX_MANIFOLD_ENTRY_H
#define HAVOK_BOX_MANIFOLD_ENTRY_H

#include "layout_checks.h"

enum
{
	k_havok_box_manifold_capacity = 8,
	k_havok_box_complete_face_contacts = 4,
	k_havok_box_first_face_axis_last = 2,
	k_havok_box_second_face_axis_last = 5,
	k_havok_box_normal_cache_min_contacts = 2
};

#define k_havok_box_second_face_axis_base 3
#define k_havok_box_edge_axis_mask 0xf
#define k_havok_box_corner_bit_shift 4
#define k_havok_box_corner_row_offset_mask 0xf0

/* For a corner touching a face, first gives the face axis (0 to 2 on the first box, 3 to 5 on the
   second). Bits 4 to 6 of second select the other box's corner. Bit 11 is set when the offset from
   the first center to the second is negative along the face axis. For two edges, first has 0x4000
   set. Each word gives its box's edge axis in bits 0 to 3 and a corner in bits 4 to 6. */
struct s_havok_box_manifold_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short contact_id;
};

enum e_havok_box_axis
{
	_havok_box_axis_x = 0,
	_havok_box_axis_y = 1,
	_havok_box_axis_z = 2
};

// A lookup compares only the two features. Insertion copies all three words of the key.
struct s_havok_box_feature_pair
{
	unsigned short first;
	unsigned short second;
};

struct s_havok_box_feature_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short contact_id;
};

CHECK_SIZE(s_havok_box_feature_pair, 0x4);
CHECK_SIZE(s_havok_box_feature_entry, 0x6);
CHECK_OFFSET(s_havok_box_feature_entry, contact_id, 0x4);

struct s_havok_box_feature_result
{
	bool value;

	s_havok_box_feature_result(bool value_)
	{
		value = value_;
	}

	bool is_set() const { return value; }
};

CHECK_SIZE(s_havok_box_feature_result, 0x1);

class c_havok_box_feature_set
{
public:
	char unknown0[0x20];
	s_havok_box_feature_entry entries[k_havok_box_manifold_capacity];
	long face_contact_count;
	int count;

	s_havok_box_feature_result contains(const s_havok_box_feature_pair *pair) const;
	int havok_box_insert_feature_pair(long first_body, long second_body, const s_havok_box_feature_entry *entry);
};

CHECK_OFFSET(c_havok_box_feature_set, entries, 0x20);
CHECK_OFFSET(c_havok_box_feature_set, face_contact_count, 0x50);
CHECK_OFFSET(c_havok_box_feature_set, count, 0x54);
CHECK_SIZE(c_havok_box_feature_set, 0x58);

// A face axis goes with the opposite corner and the face sign in corner_or_edge.
// For an edge pair, bit 14 of the first word is set and each word identifies one edge.
// The contact manager supplies id when it accepts the contact.
struct s_havok_box_feature_key
{
	unsigned short face_axis_or_first_edge;
	unsigned short corner_or_edge;
	unsigned short id;
};

CHECK_SIZE(s_havok_box_feature_key, 0x6);
CHECK_OFFSET(s_havok_box_feature_key, corner_or_edge, 0x2);
CHECK_OFFSET(s_havok_box_feature_key, id, 0x4);

// The search reads the same entries as c_havok_box_feature_set.
// full means the search has enough contacts, even if some of the eight entries are free.
// Four face contacts suffice. With at least three contacts, the search also has enough
// if no edge of either box has exactly one contact counted against it.
class c_havok_box_feature_table
{
public:
	char unknown0[0x20];
	s_havok_box_feature_key keys[k_havok_box_manifold_capacity];
	long face_contact_count;
	int count;
	bool full;
};

CHECK_OFFSET(c_havok_box_feature_table, keys, 0x20);
CHECK_OFFSET(c_havok_box_feature_table, face_contact_count, 0x50);
CHECK_OFFSET(c_havok_box_feature_table, count, 0x54);
CHECK_OFFSET(c_havok_box_feature_table, full, 0x58);
CHECK_SIZE(c_havok_box_feature_table, 0x5c);

class c_havok_box_coverage_manifold;

class c_havok_box_manifold_completion
{
public:
	/* Sets the done flag when the boxes have enough contacts. Each mask selects the axis closest to
	   the contact normal on its box (0x10 for x, 0x20 for y, 0x40 for z). */
	void havok_box_check_manifold_completion(c_havok_box_coverage_manifold *manifold,
		long first_face_axis_mask, long second_face_axis_mask);
};

#endif

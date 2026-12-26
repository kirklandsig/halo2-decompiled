#ifndef HAVOK_BOX_MANIFOLD_ENTRY_H
#define HAVOK_BOX_MANIFOLD_ENTRY_H

enum
{
	k_havok_box_manifold_capacity = 8,
	k_havok_box_first_face_axis_last = 2,
	k_havok_box_second_face_axis_last = 5,
	k_havok_box_normal_cache_min_contacts = 2
};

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

#endif

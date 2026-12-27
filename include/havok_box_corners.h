/* Sign vectors for the eight corners of a box. The three low bits of a corner index select the negative ends
   of the x, y and z axes. Multiply the signs by the box half extents to get the local corner. The fourth
   component is zero. */

#ifndef HAVOK_BOX_CORNERS_H
#define HAVOK_BOX_CORNERS_H

enum
{
	k_havok_box_sign_count = 8,
	k_havok_box_sign_lanes = 4
};

extern __declspec(align(16)) const float g_havok_box_contact_sign_table[k_havok_box_sign_count][k_havok_box_sign_lanes];

#endif

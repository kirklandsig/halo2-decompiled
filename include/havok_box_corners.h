#ifndef HAVOK_BOX_CORNERS_H
#define HAVOK_BOX_CORNERS_H
// Havok (third-party physics library): the signs of the eight corners of a box, four floats each, the last of
// them 0. The index is the corner's three bits, where a set bit means the negative end of the x, y or z axis.
// The table is defined in src/havok_box_contact_reconstruction.cpp.

extern __declspec(align(16)) const float g_havok_box_contact_sign_table[8][4];

#endif

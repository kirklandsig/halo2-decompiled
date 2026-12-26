/* Default settings of a box shape. */

#ifndef HAVOK_BOX_DESCRIPTION_DEFAULTS_H
#define HAVOK_BOX_DESCRIPTION_DEFAULTS_H

/* Construct a box description in 0x20 bytes of caller storage with a zero user value,
   g_havok_default_convex_radius and three unit half extents. The fourth component starts at zero.
   The box constructor replaces it with the smallest half extent. */
void __cdecl havok_box_type_init_description(void *memory);

#endif

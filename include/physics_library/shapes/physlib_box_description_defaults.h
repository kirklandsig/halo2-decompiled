/* Default settings of a box shape. */

#ifndef PHYSLIB_BOX_DESCRIPTION_DEFAULTS_H
#define PHYSLIB_BOX_DESCRIPTION_DEFAULTS_H

/* Constructs an s_physlib_default_box_description in 0x20 bytes of caller storage with a zero user value,
   g_physlib_default_convex_radius and three unit half extents. The fourth component starts at zero.
   The box constructor stores the smallest half extent in the fourth component of its own copy. */
void __cdecl physlib_box_type_init_description(void *memory);

#endif

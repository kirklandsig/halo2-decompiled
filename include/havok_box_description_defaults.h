/* Default settings of a box shape. */

#ifndef HAVOK_BOX_DESCRIPTION_DEFAULTS_H
#define HAVOK_BOX_DESCRIPTION_DEFAULTS_H

/* Constructs a box description in the memory given, with the default radius
   (g_havok_default_convex_radius) and all three half extents set to one. */
void __cdecl havok_box_type_init_description(void *memory);

#endif

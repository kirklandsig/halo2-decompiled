/* Sets up the description that a box query volume is built from, with both of its corners zero. */

#ifndef HAVOK_BOX_VOLUME_DEFAULTS_H
#define HAVOK_BOX_VOLUME_DEFAULTS_H

/* The operation of the type descriptor g_havok_box_volume_type that builds a description in the memory it
   is given. */
void __cdecl havok_box_volume_initialize_description(void *memory);

#endif

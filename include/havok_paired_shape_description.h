/* Initializes a paired shape description, which carries a user value and two child references.
   In a paired shape the first child supplies bounds and screens contacts and casts for the second child,
   which also handles ray queries directly. */

#ifndef HAVOK_PAIRED_SHAPE_DESCRIPTION_H
#define HAVOK_PAIRED_SHAPE_DESCRIPTION_H

/* Construct an s_havok_paired_shape_description (havok_paired_shape_export.h) in the caller's storage
   with the user value and both child pointers cleared. */
void __cdecl havok_paired_shape_init_description(void *memory);

#endif

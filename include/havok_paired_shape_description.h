/* Initializes a paired shape description, which carries a user value and two child references.
   In a paired shape the first child supplies bounds and screens contacts and casts for the second child,
   which also handles ray queries directly. */

#ifndef HAVOK_PAIRED_SHAPE_DESCRIPTION_H
#define HAVOK_PAIRED_SHAPE_DESCRIPTION_H

/* Initialize a paired shape description in the caller's storage with the user value and both child
   pointers cleared. The implementation constructs s_havok_empty_paired_shape. Its three fields have
   the layout of s_havok_paired_shape_description in havok_paired_shape_export.h. */
void __cdecl havok_paired_shape_init_description(void *memory);

#endif

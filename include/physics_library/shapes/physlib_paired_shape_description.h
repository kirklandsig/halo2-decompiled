/* Initializes a paired shape description, which carries a user value and two child references.
   In a paired shape the first child supplies bounds and screens contacts and casts for the second child,
   which also handles ray queries directly. */

#ifndef PHYSLIB_PAIRED_SHAPE_DESCRIPTION_H
#define PHYSLIB_PAIRED_SHAPE_DESCRIPTION_H

/* Initialize a paired shape description in the caller's storage with the user value and both child
   pointers cleared. The implementation constructs s_physlib_empty_paired_shape. Its three fields have
   the layout of s_physlib_paired_shape_description in physlib_paired_shape_export.h. */
void __cdecl physlib_paired_shape_init_description(void *memory);

#endif

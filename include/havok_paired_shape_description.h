/* A paired shape description carries a user value and two child references. */

#ifndef HAVOK_PAIRED_SHAPE_DESCRIPTION_H
#define HAVOK_PAIRED_SHAPE_DESCRIPTION_H

/* Construct the description in the caller's storage with the user value and both child pointers cleared. */
void __cdecl havok_paired_shape_init_description(void *memory);

#endif

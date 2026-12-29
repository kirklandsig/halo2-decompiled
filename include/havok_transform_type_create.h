/* The type callbacks create transform shapes and initialize descriptions in caller-supplied storage. */

#ifndef HAVOK_TRANSFORM_TYPE_CREATE_H
#define HAVOK_TRANSFORM_TYPE_CREATE_H

class c_havok_transform_shape;
struct s_havok_transform_shape_input;

/* Returns a new shape that retains info.child. Supply the child before calling. */
c_havok_transform_shape *__cdecl havok_transform_type_create(s_havok_transform_shape_input const &info);

/* Initializes an 80-byte description in caller-supplied storage with a zero user value, no child and
   the identity transform. havok_transform_type_create reads it as s_havok_transform_shape_input. */
void __cdecl havok_transform_type_init_description(void *memory);

#endif

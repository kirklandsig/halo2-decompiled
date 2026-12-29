/* The type callbacks create transform shapes and initialize descriptions in caller-supplied storage. */

#ifndef PHYSLIB_TRANSFORM_TYPE_CREATE_H
#define PHYSLIB_TRANSFORM_TYPE_CREATE_H

class c_physlib_transform_shape;
struct s_physlib_transform_shape_input;

/* Returns a new shape that retains info.child. Supply the child before calling. */
c_physlib_transform_shape *__cdecl physlib_transform_type_create(s_physlib_transform_shape_input const &info);

/* Initializes an 80-byte description in caller-supplied storage with a zero user value, no child and
   the identity transform. physlib_transform_type_create reads it as s_physlib_transform_shape_input. */
void __cdecl physlib_transform_type_init_description(void *memory);

#endif

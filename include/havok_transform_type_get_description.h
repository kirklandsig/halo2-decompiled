/* Copies the transform shape's user value, child pointer and placement into a description.
   The copy leaves the child's reference count unchanged. */

#ifndef HAVOK_TRANSFORM_TYPE_GET_DESCRIPTION_H
#define HAVOK_TRANSFORM_TYPE_GET_DESCRIPTION_H

class c_havok_transform_shape_view;
struct s_havok_transform_shape_values;

void __cdecl havok_transform_type_get_description(
	c_havok_transform_shape_view const *object, s_havok_transform_shape_values *out);

#endif

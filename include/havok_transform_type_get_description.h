/* The type descriptor uses this callback to copy the user value, child and placement from a transform
   shape. */

#ifndef HAVOK_TRANSFORM_TYPE_GET_DESCRIPTION_H
#define HAVOK_TRANSFORM_TYPE_GET_DESCRIPTION_H

class c_havok_transform_shape_view;
struct s_havok_transform_shape_values;

void __cdecl havok_transform_type_get_description(
	c_havok_transform_shape_view const *object, s_havok_transform_shape_values *out);

#endif

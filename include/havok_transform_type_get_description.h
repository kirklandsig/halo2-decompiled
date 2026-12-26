/* Copies the transform shape's user value, child pointer and placement into a description.
   The copy leaves the child's reference count unchanged. */

#ifndef HAVOK_TRANSFORM_TYPE_GET_DESCRIPTION_H
#define HAVOK_TRANSFORM_TYPE_GET_DESCRIPTION_H

#include <xmmintrin.h>
#include "layout_checks.h"

struct s_extent_transform;
class c_havok_bounded_child;

/* The export view of s_havok_transform_shape_input copies the child address as a word
   and names the four transform columns separately. */
struct s_havok_transform_shape_values
{
	long user_value;
	long child;
	char field_8[8];
	__m128 rotation_x;
	__m128 rotation_y;
	__m128 rotation_z;
	__m128 translation;
};

/* The bounds query uses the child slot of c_havok_transform_shape and passes the rotation
   columns and translation together as an s_extent_transform. */
class c_havok_transform_shape_view
{
public:
	char field_0[0xc];
	c_havok_bounded_child *child;
	__m128 rotation_x;
	__m128 rotation_y;
	__m128 rotation_z;
	__m128 translation;

	void havok_transform_shape_get_description(s_havok_transform_shape_values *out) const;
	void havok_transform_shape_get_bounds(s_extent_transform const *transform, long tolerance, long bounds);
};

CHECK_OFFSET(s_havok_transform_shape_values, child, 4);
CHECK_OFFSET(s_havok_transform_shape_values, rotation_x, 0x10);
CHECK_SIZE(s_havok_transform_shape_values, 0x50);

void __cdecl havok_transform_type_get_description(
	c_havok_transform_shape_view const *object, s_havok_transform_shape_values *out);

#endif

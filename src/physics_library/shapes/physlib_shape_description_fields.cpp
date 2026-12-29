// @flags /O2 /GL-
// Many shape descriptions, the records from which shapes are created, start with a user value, a number for the
// game's own use, followed by a radius or a child shape. This file copies these two fields from a shape and
// clears them at the start of a tree shape's description.

#include "physlib_shape_descriptions.h"
#include "physlib_shape_export.h"
#include "shape_user_value.h"

// Copies the shape's user value and the field after it, at offset 0xc in the shape, into the description.
// The second field can hold a radius or a child pointer. The copy preserves its bits.
// @retail 0x2fc4e0
void c_physlib_shape_export_view::physlib_shape_export_common_fields(s_physlib_shape_export_values *out) const
{
	((c_physlib_shape_user_value const *)this)->physlib_shape_get_user_value(&out->user_value);
	out->radius_or_child = radius_or_child;
}

// Starts the description of a shape that refers to one child, such as a tree shape, with no child.
// The constructor of the base, s_physlib_shape_description, sets the user value to zero.
// @retail 0x2fc500
s_physlib_shape_reference_description::s_physlib_shape_reference_description()
{
	child = 0;
}

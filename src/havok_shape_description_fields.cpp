// @flags /O2 /GL-
// Many shape descriptions start with the user value followed by the radius or the child shape.
// This file copies these two fields from a shape and starts an empty description for a wrapper.

#include "havok_sweep_settings.h"
#include "havok_shape_export.h"
#include "shape_user_value.h"

// Copies the shape's user value and the field after it, at offset 0xc in the shape, into the description.
// The second field can hold a radius or a child pointer. The copy preserves its bits.
// @retail 0x2fc4e0
void c_havok_shape_export_view::havok_shape_export_common_fields(s_havok_shape_export_values *out) const
{
	((c_havok_shape_user_value const *)this)->havok_shape_get_user_value(&out->user_value);
	out->radius_or_child = radius_or_child;
}

// Initializes a wrapper description with a zero user value and no child shape.
// The base s_havok_shape_description constructor sets the user value to zero.
// @retail 0x2fc500
s_havok_empty_shape_pair::s_havok_empty_shape_pair()
{
	child = 0;
}

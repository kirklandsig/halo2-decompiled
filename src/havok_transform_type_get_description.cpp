// @flags /O2 /GL-
// The type descriptor uses this callback to copy the user value, child and placement from a transform shape.

#include "havok_transform_type_get_description.h"

// @retail 0x2df4a0
void __cdecl havok_transform_type_get_description(c_havok_transform_shape_view const *object, s_havok_transform_shape_values *out)
{
	object->havok_transform_shape_get_description(out);
}

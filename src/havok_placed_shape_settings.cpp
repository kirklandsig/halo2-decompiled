// @flags /O2 /GL-
// Havok (third-party physics library): an object placed by a transform
// filling a description, and set from one.
#include "placed_shape_312800.h"

// Copies the object settings, rotation and translation of a placed shape into a description.
// @retail 0x30b5f0
void __cdecl havok_placed_shape_get_description(c_havok_placed_query_shape const *object, s_havok_placed_shape_description *description)
{
	object->havok_query_shape_get_description(description);
}

// Applies the description to a placed shape and updates its pose if the transform changed beyond tolerance.
// @retail 0x30b600
void __cdecl havok_placed_shape_apply_description(c_havok_placed_query_shape *object, s_havok_placed_shape_description const *description)
{
	object->havok_query_shape_apply_description(description);
}

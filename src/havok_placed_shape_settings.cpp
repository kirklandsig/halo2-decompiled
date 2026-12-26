// @flags /O2 /GL-
// Export appends properties to an empty list and includes the collision shape and broad phase type.
// Applying a description changes
// only the filter, properties and pose. Shape replacement has its own entry point.
#include "placed_query_shape.h"
#include "havok_placed_shape_settings.h"

// @retail 0x30b5f0
void __cdecl havok_placed_shape_get_description(c_havok_placed_query_shape const *object, s_havok_placed_shape_description *description)
{
	object->havok_query_shape_get_description(description);
}

// The pose changes only when the new transform differs by more than the tolerance.
// Changing the pose requires a world.
// @retail 0x30b600
void __cdecl havok_placed_shape_apply_description(c_havok_placed_query_shape *object, s_havok_placed_shape_description const *description)
{
	object->havok_query_shape_apply_description(description);
}

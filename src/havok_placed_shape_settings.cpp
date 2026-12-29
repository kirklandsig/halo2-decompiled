// @flags /O2 /GL-
// The placed query volume's callbacks copy its filter, properties and pose to and from a description.
// Export expects an empty property list and also records the collision shape and broad phase type.
// Applying the description leaves those two settings alone.
#include "placed_query_shape.h"
#include "havok_placed_shape_settings.h"

// @retail 0x30b5f0
void __cdecl havok_placed_shape_get_description(c_havok_placed_query_volume const *object, s_havok_placed_shape_description *description)
{
	object->havok_query_shape_get_description(description);
}

// Applies the description's filter, properties and pose to the placed query volume.
// The pose changes only when the new transform differs by more than the tolerance and requires a world to change.
// @retail 0x30b600
void __cdecl havok_placed_shape_apply_description(c_havok_placed_query_volume *object, s_havok_placed_shape_description const *description)
{
	object->havok_query_shape_apply_description(description);
}

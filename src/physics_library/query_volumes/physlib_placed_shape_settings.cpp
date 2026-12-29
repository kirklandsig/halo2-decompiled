// @flags /O2 /GL-
// The type descriptor of a transform query volume (physlib_class_descriptors.cpp) uses these callbacks to copy the
// volume's filter, properties and pose to and from a description.
// Export expects an empty property list and also records the collision shape and broad phase type.
// Applying the description leaves those two settings alone.
#include "placed_query_shape.h"
#include "physlib_placed_shape_settings.h"

// @retail 0x30b5f0
void __cdecl physlib_placed_shape_get_description(c_physlib_placed_query_volume const *object, s_physlib_placed_shape_description *description)
{
	object->physlib_query_shape_get_description(description);
}

// Applies the description's filter, properties and pose to the placed query volume.
// The pose changes only if an x, y or z component of a rotation column or the translation differs by more than
// 0.0001. The volume must then belong to a world so it can update its bounds and overlaps.
// @retail 0x30b600
void __cdecl physlib_placed_shape_apply_description(c_physlib_placed_query_volume *object, s_physlib_placed_shape_description const *description)
{
	object->physlib_query_shape_apply_description(description);
}

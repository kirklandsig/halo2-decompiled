// @flags /O2 /GL-

// The Havok type descriptor uses these callbacks to save and restore a box query volume.
#include "havok_box_volume_callbacks.h"
#include "havok_bounds_description.h"

// Fills the description with the volume's shape, broadphase type, collision filter, properties and bounds.
// It appends the properties, so the description must start with an empty property list.
// @retail 0x312280
void __cdecl havok_box_volume_export(c_havok_bounds_volume_export_view const *object, c_contact_query_bounds_info *description)
{
	object->havok_bounds_volume_get_description(description);
}

class c_havok_box_volume_writer
{
public:
	void havok_bounds_volume_apply_description(void const *description);
};

// Applies the description to the box volume. The filter and properties always take effect. If either corner
// moves beyond the tolerance on any axis, both corners are replaced and a volume in a world updates its overlaps.
// @retail 0x312290
void __cdecl havok_box_volume_import(c_havok_box_volume_writer *object, c_contact_query_bounds_info const *description)
{
	object->havok_bounds_volume_apply_description(description);
}

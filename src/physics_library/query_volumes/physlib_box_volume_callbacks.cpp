// @flags /O2 /GL-

// The type descriptor of box query volumes uses these callbacks to save and restore one.
#include "physlib_box_volume_callbacks.h"
#include "physlib_bounds_description.h"

// Fills the description with the volume's shape, broadphase type, collision filter, properties and bounds.
// It appends the properties, so the description must start with an empty property list.
// @retail 0x312280
void __cdecl physlib_box_volume_export(c_physlib_bounds_volume_export_view const *object, c_contact_query_bounds_info *description)
{
	object->physlib_bounds_volume_get_description(description);
}

class c_physlib_box_volume_writer
{
public:
	void physlib_bounds_volume_apply_description(void const *description);
};

// Applies the description to the box volume. The filter and properties always take effect. If either corner
// moves beyond the tolerance on any axis, both corners are replaced and a volume in a world updates its overlaps.
// @retail 0x312290
void __cdecl physlib_box_volume_import(c_physlib_box_volume_writer *object,
	c_contact_query_bounds_info const *description)
{
	object->physlib_bounds_volume_apply_description(description);
}

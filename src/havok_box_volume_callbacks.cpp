// @flags /O2 /GL-

#include "havok_box_volume_callbacks.h"

// These two callbacks in g_havok_box_volume_callback_table read and write the settings of an
// axis-aligned query volume, including its collision filter, properties and two corners.
class c_havok_bounds_volume_snapshot
{
public:
	void havok_bounds_volume_get_description(s_havok_bounds_volume_description *description) const;
};

// Export appends the volume's properties, so the description must start with an empty property list.
// @retail 0x312280
void __cdecl havok_box_volume_export(c_havok_bounds_volume_snapshot const *object, s_havok_bounds_volume_description *description)
{
	object->havok_bounds_volume_get_description(description);
}

class c_havok_box_volume_writer
{
public:
	void havok_bounds_volume_apply_description(void const *description);
};

// Always applies the filter and properties. If either corner moves by more than 0.0001 on any axis,
// both corners are replaced and a volume in a world updates its overlaps.
// @retail 0x312290
void __cdecl havok_box_volume_import(c_havok_box_volume_writer *object, void const *description)
{
	object->havok_bounds_volume_apply_description(description);
}

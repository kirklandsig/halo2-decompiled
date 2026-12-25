// @flags /O2 /GL-

#include "havok_box_volume_callbacks.h"

class c_havok_bounds_volume_snapshot
{
public:
	void havok_bounds_volume_get_description(s_havok_bounds_volume_description *description) const;
};

// Fills the description with the properties and the two corners of the volume.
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

// Applies the description. The volume's overlaps are brought up to date only when a corner has moved by more
// than 0.0001 on some axis.
// @retail 0x312290
void __cdecl havok_box_volume_import(c_havok_box_volume_writer *object, void const *description)
{
	object->havok_bounds_volume_apply_description(description);
}

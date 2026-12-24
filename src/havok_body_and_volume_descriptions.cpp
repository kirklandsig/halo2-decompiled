// @flags /O2 /GL-
// Havok (third-party physics library): an object with a motion set from its
// description, and two free functions that have objects fill their
// descriptions.
#include "motion_description_3115a0.h"

// sets the object from the description: the base part, then the motion
// @retail 0x312260
void c_havok_body_motion_view::havok_body_set_description(s_havok_body_motion_description const *description)
{
	havok_entity_apply_description(description);
	havok_body_apply_motion_settings(description);
}

struct s_havok_bounds_volume_description;

class c_havok_bounds_volume_snapshot
{
public:
	void havok_bounds_volume_get_description(s_havok_bounds_volume_description *description) const;
};

// Fills a description with the properties and corners of a box query volume.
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

// Applies a box description and refreshes the volume overlaps when its bounds change.
// @retail 0x312290
void __cdecl havok_box_volume_import(c_havok_box_volume_writer *object, void const *description)
{
	object->havok_bounds_volume_apply_description(description);
}

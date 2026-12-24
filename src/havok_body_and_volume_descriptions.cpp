// @flags /O2 /GL-
// Havok (third-party physics library): copying between objects and their descriptions: a rigid body set from
// one, and the export and import operations in the type descriptor of the box query volume.
#include "havok_motion_description.h"

// Sets the properties that all entities have, then those of the motion: kind, velocities, mass and so on.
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

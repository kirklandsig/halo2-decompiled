// @flags /O2 /GL-
// Havok applies a description to an existing rigid body.
#include "havok_motion_description.h"

// Applies the filter, properties, material and contact delay before the motion settings.
// The body keeps its shape, broad phase type, position and rotation.
// @retail 0x312260
void c_havok_body_motion_view::havok_body_set_description(s_havok_body_motion_description const *description)
{
	havok_entity_apply_description(description);
	havok_body_apply_motion_settings(description);
}

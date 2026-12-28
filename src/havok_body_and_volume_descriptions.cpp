// @flags /O2 /GL-
// Applies entity and motion settings to an existing rigid body. The body keeps its shape, broad phase
// type, position and rotation. havok_body_apply_motion.cpp handles the motion settings.
// The broad phase finds bodies whose bounding boxes overlap.
// Despite its name the file holds nothing about volumes: havok_query_volume_bounds_update.cpp applies the
// descriptions of box volumes.
// Havok is a third-party physics library.
#include "havok_motion_description.h"

// Applies a description to an existing body. The collision filter and properties come first, then the material
// kind, which chooses how contacts are handled, and the number of contact calls to skip between reports.
// The motion settings follow, with friction and restitution.
// The body keeps its shape, broad phase type, position and rotation.
// @retail 0x312260
void c_havok_body_motion_view::havok_body_set_description(s_havok_body_motion_description const *description)
{
	havok_entity_apply_description(description);
	havok_body_apply_motion_settings(description);
}

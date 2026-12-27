// @flags /O2 /GL-
// Applies entity and motion settings to an existing rigid body. The body keeps its shape, broad phase
// type, position and rotation. havok_body_apply_motion.cpp handles the motion settings.
// The broad phase finds bodies whose bounding boxes overlap.
// havok_query_volume_bounds_update.cpp applies box volume descriptions.
// Havok is a third-party physics library.
#include "havok_motion_description.h"

// Applies the filter, properties, material and contact delay before the motion settings.
// The body keeps its shape, broad phase type, position and rotation.
// @retail 0x312260
void c_havok_body_motion_view::havok_body_set_description(s_havok_body_motion_description const *description)
{
	havok_entity_apply_description(description);
	havok_body_apply_motion_settings(description);
}

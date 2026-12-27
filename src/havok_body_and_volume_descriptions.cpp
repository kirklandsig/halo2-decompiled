// @flags /O2 /GL-
// Applying a whole description to a rigid body that already exists. havok_body_apply_motion.cpp has the
// motion part. Box volume descriptions are applied in havok_query_volume_bounds_update.cpp.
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

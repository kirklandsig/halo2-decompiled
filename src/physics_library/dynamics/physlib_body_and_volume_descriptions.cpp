// @flags /O2 /GL-
// Applies entity and motion settings to an existing rigid body. The body keeps its shape, broad phase
// type, position and rotation. physlib_body_apply_motion.cpp handles the motion settings.
// The broad phase finds bodies whose bounding boxes overlap.
// Despite its name the file holds nothing about volumes: physlib_query_volume_bounds_update.cpp applies the
// descriptions of box volumes.
#include "physlib_motion_description.h"

// Applies a description to an existing body. The collision filter and properties come first, then the contact
// response type and report delay. Both bodies' response types select the contact manager. The smaller unsigned
// delay gives the number of processing calls to skip between update reports.
// The motion settings follow, with friction and restitution.
// The body keeps its shape, broad phase type, position and rotation.
// @retail 0x312260
void c_physlib_body_motion_view::physlib_body_set_description(s_physlib_body_motion_description const *description)
{
	physlib_entity_apply_description(description);
	physlib_body_apply_motion_settings(description);
}

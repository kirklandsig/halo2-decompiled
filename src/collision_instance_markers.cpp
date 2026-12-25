// @flags /O2 /arch:SSE /Gr
/* The shape that stands for one instance of the level's geometry when the physics engine casts a ray through
   a cluster's tree of instances. */

#include "collision_instance_markers.h"
#include "shape_user_value.h"

/* a hit, as the callback receives it; only the fraction of the ray is set */
struct __declspec(align(16)) s_collision_marker_hit
{
	byte field_00[0x14];
	real fraction;
	byte field_18[8];
};

class c_collision_marker_callback
{
public:
	virtual void v0(void const *context, s_collision_marker_hit const *result) {}
};

// Returns the descriptor of the base type of all shapes.
void *c_marker_collection::c_marker_object::get_type_descriptor()
{
	return ((c_havok_shape_user_value *)this)->havok_shape_get_base_type();
}

// Reports the instance to the callback as a hit at the very end of the ray, without a test of its own. The
// callback (c_collision_instance_query) then tests the line against the instance's geometry.
// @retail 0x244be0
void c_marker_collection::c_marker_object::collision_marker_report_hit(void const *query, void const *context, c_collision_marker_callback *callback)
{
	s_collision_marker_hit result;
	result.fraction = 1.0f;
	callback->v0(context, &result);
}

// @flags /O2 /GL-
// Havok (third-party physics library): the child shape's constructor from a
// child, a value and a distance, with the default radius and a second
// distance of 5.
#include "child_shape_2dbfc0.h"

// the default radius, 0.05 (src/havok_radius_description_defaults.cpp)
extern float g_havok_default_convex_radius;

// Wraps a child shape and extends its bounds along the motion of the owning body.
// @retail 0x2dbfc0
c_havok_swept_shape::c_havok_swept_shape(long arg_0, void *arg_1, float arg_2)
	: c_havok_sweep_radius_base(g_havok_default_convex_radius), child((c_havok_sweep_radius_base *)arg_0)
{
	c_havok_sweep_radius_base *child_ = (c_havok_sweep_radius_base *)arg_0;
	sweep_offset = _mm_setzero_ps();
	child_->reference_count++;
	owner_body = (long)arg_1;
	distance_squared = arg_2 * arg_2;
	distance = arg_2;
	second_distance = 5.0f;
	float gap = arg_2 - 5.0f;
	shortfall_squared = gap * gap;
	radius = child_->radius;
}

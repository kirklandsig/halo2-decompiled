// @flags /O2 /GL-
// A swept shape built for a body holds a reference to the child and takes its radius.
// The speed reduction starts at 5.
#include "havok_swept_shape.h"

// The default convex radius is 0.05 until the constructor copies the child radius.
extern float g_havok_default_convex_radius;

// @retail 0x2dbfc0
c_havok_swept_shape::c_havok_swept_shape(long wrapped_shape, void *owner, float initial_speed_threshold)
	: c_havok_sweep_radius_base(g_havok_default_convex_radius), child((c_havok_sweep_radius_base *)wrapped_shape)
{
	c_havok_sweep_radius_base *child_ = (c_havok_sweep_radius_base *)wrapped_shape;
	sweep_offset = _mm_setzero_ps();
	child_->reference_count++;
	owner_body = (long)owner;
	speed_threshold_squared = initial_speed_threshold * initial_speed_threshold;
	speed_threshold = initial_speed_threshold;
	speed_reduction = 5.0f;
	float reduced_threshold = initial_speed_threshold - 5.0f;
	reduced_speed_threshold_squared = reduced_threshold * reduced_threshold;
	radius = child_->radius;
}

// @flags /O2 /GL-
// A swept shape built for a body holds a reference to the child and takes its radius.
// The speed reduction starts at 5.
#include "physlib_swept_shape.h"

// Default convex radius (0.05). The base class initializes radius to this value until the
// constructor copies the child radius.
extern float g_physlib_default_convex_radius;

// @retail 0x2dbfc0
c_physlib_swept_shape::c_physlib_swept_shape(long wrapped_shape, void *owner, float initial_speed_threshold)
	: c_physlib_typed_rounded_shape_base(g_physlib_default_convex_radius), child((c_physlib_typed_rounded_shape_base *)wrapped_shape)
{
	c_physlib_typed_rounded_shape_base *child_ = (c_physlib_typed_rounded_shape_base *)wrapped_shape;
	sweep_offset = _mm_setzero_ps();
	child_->reference_count++;
	owner_body = (long)owner;
	speed_threshold_squared = initial_speed_threshold * initial_speed_threshold;
	speed_threshold = initial_speed_threshold;
	speed_reduction = k_physlib_default_sweep_speed_reduction;
	float reduced_threshold = initial_speed_threshold - k_physlib_default_sweep_speed_reduction;
	reduced_speed_threshold_squared = reduced_threshold * reduced_threshold;
	radius = child_->radius;
}

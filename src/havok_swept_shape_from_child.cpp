// @flags /O2 /GL-
// A swept shape built for a body holds a reference to the child and takes its radius.
// The speed reduction starts at 5.
#include "havok_swept_shape.h"

// The default convex radius is 0.05 until the constructor copies the child radius.
extern float g_havok_default_convex_radius;

// @retail 0x2dbfc0
c_havok_swept_shape::c_havok_swept_shape(long wrapped_shape, void *owner, float speed_threshold)
	: c_havok_sweep_radius_base(g_havok_default_convex_radius), child((c_havok_sweep_radius_base *)wrapped_shape)
{
	c_havok_sweep_radius_base *child_ = (c_havok_sweep_radius_base *)wrapped_shape;
	sweep_offset = _mm_setzero_ps();
	child_->reference_count++;
	owner_body = (long)owner;
	distance_squared = speed_threshold * speed_threshold;
	distance = speed_threshold;
	second_distance = 5.0f;
	float gap = speed_threshold - 5.0f;
	shortfall_squared = gap * gap;
	radius = child_->radius;
}

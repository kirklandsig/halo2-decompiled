// @flags /O2 /GL-
// A phantom pairs a collision shape with a listener that reports when a body enters or leaves. The physics library
// treats the listener as a shape too. It has no extent of its own and ignores ray casts.
#include "shape_contact_listener.h"
#include "shape_bounds_projection.h"
#include "pair_agent_base.h"

// Writes two zero vectors as the bounding box, regardless of the transform and tolerance.
// @retail 0x2fdfb0
void c_shape_contact_listener::get_bounds(s_physlib_bounds_transform const &transform, float tolerance,
	__m128 *out) const
{
	out[0] = _mm_setzero_ps();
	out[1] = _mm_setzero_ps();
}

// The listener's reach is zero in every direction because get_bounds gives a box at the origin without extent.
float c_shape_contact_listener::reach(__m128 const &direction) const
{
	return ((c_physlib_bounded_shape const *)this)->physlib_shape_reach_from_bounds(direction);
}

// Collects nothing: the function that it shares with the pair agents is empty.
void c_shape_contact_listener::collect_hits(void const *ray, void const *body, void const *collector)
{
	((c_physlib_pair_cast_agent *)this)->ignore_filter_change(ray, body, collector);
}

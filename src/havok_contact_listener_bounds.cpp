// @flags /O2 /GL-
// Havok (third-party physics library): the size and cast queries of the contact listener, a shape without any
// extent of its own that only reports contacts.
#include "shape_contact_listener.h"
#include "shape_bounds_projection.h"
#include "pair_agent_base.h"

// The bounding box is two zero vectors, whatever the transform and tolerance.
// @retail 0x2fdfb0
void c_shape_contact_listener::get_bounds(s_havok_bounds_transform const &transform, float tolerance, __m128 *out) const
{
	out[0] = _mm_setzero_ps();
	out[1] = _mm_setzero_ps();
}

float c_shape_contact_listener::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}

// Collects nothing: the function that it shares with the pair agents is empty.
void c_shape_contact_listener::collect_hits(void const *ray, void const *body, void const *collector)
{
	((c_havok_pair_cast_agent *)this)->callback_ignore_three_arguments(ray, body, collector);
}

// @flags /O2 /GL- /GX
// The physics library runs overlap and closest-point queries with the transformed child first.
// The collectors restore the caller's shape order when the transform shape comes second.
// The overlap collector ignores the caller's stop flag.
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"

// @retail 0x2ed3a0
void c_physlib_transform_overlap_view::physlib_transform_agent_penetrations_swapped(
	void const *other_body, void const *transform_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	physlib_transform_agent_penetrations(transform_body, other_body, input, &swapped);
}

// Queries closest points with the transformed child first and reports them in the caller's body order.
// The collector moves each hit to the other body, reverses the normal and copies the caller's
// distance limit after forwarding the hit.
// @retail 0x2ed400
void c_physlib_transform_distance_view::physlib_transform_agent_closest_points_swapped(
	void const *other_body, void const *transform_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector flipped(collector);
	physlib_transform_agent_closest_points(transform_body, other_body, input, &flipped);
}

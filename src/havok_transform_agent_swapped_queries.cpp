// @flags /O2 /GL- /GX
// Havok runs overlap and closest-point queries with the transformed child first.
// The collectors restore the caller's shape order when the transform shape comes second.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

// @retail 0x2ed3a0
void c_havok_transform_overlap_view::havok_transform_agent_penetrations_swapped(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_transform_agent_penetrations(b, a, input, &swapped);
}

// The collector reports each hit from the other side while keeping the nearest distance.
// @retail 0x2ed400
void c_havok_transform_distance_view::havok_transform_agent_closest_points_swapped(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_transform_agent_closest_points(b, a, input, &flipped);
}

// @flags /O2 /GL- /GX
// When the transform shape comes second, these queries swap the shapes and restore the caller's order
// when reporting results.

#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_transform_swapped_queries.h"
#include "havok_transform_child_queries.h"

// The collector swaps each penetrating pair back before reporting it.
// It ignores the caller's stop flag.
// @retail 0x2ed0b0
void __cdecl havok_transform_query_penetrations_swapped(void const *other_body, void const *wrapped_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_transform_query_penetrations(wrapped_body, other_body, input, &swapped);
}

// The collector reports each closest point from the opposite side of the pair.
// @retail 0x2ed110
void __cdecl havok_transform_query_closest_points_swapped(void const *other_body, void const *wrapped_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_transform_query_closest_points(wrapped_body, other_body, input, &flipped);
}

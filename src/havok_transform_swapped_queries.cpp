// @flags /O2 /GL- /GX
// When the transform shape comes second, these queries swap the shapes and restore the caller's order
// when reporting results.

#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_transform_swapped_queries.h"
#include "havok_transform_child_queries.h"

// Reports overlaps with the transformed child in the caller's body order.
// The collector swaps each pair back and ignores the caller's stop flag.
// @retail 0x2ed0b0
void __cdecl havok_transform_query_penetrations_swapped(void const *other_body, void const *wrapped_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_transform_query_penetrations(wrapped_body, other_body, input, &swapped);
}

// Reports closest points between the other shape and the transformed child.
// The collector moves each point to the other side of the pair and reverses the normal.
// @retail 0x2ed110
void __cdecl havok_transform_query_closest_points_swapped(void const *other_body, void const *wrapped_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_transform_query_closest_points(wrapped_body, other_body, input, &flipped);
}

// @flags /O2 /GL- /GX
// Overlap and closest point queries for a pair with a transform shape second. A transform shape places another
// shape, its child, by a transform. The queries in physlib_transform_child_queries.cpp take it first, so these
// swap the two bodies and restore the caller's order when reporting results.

#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_transform_swapped_queries.h"
#include "physlib_transform_child_queries.h"

// Reports overlaps with the transformed child in the caller's body order.
// The collector swaps each pair back and ignores the caller's stop flag.
// @retail 0x2ed0b0
void __cdecl physlib_transform_query_penetrations_swapped(void const *other_body, void const *transform_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	physlib_transform_query_penetrations(transform_body, other_body, input, &swapped);
}

// Reports closest points between the other shape and the transformed child.
// The collector moves each point to the other side of the pair and reverses the normal.
// @retail 0x2ed110
void __cdecl physlib_transform_query_closest_points_swapped(void const *other_body, void const *transform_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector flipped(collector);
	physlib_transform_query_closest_points(transform_body, other_body, input, &flipped);
}

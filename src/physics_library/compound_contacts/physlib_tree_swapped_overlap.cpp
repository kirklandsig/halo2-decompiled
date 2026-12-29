// @flags /O2 /GL- /GX
// When the tree is the first body, the overlap and distance tests run with the tree second.
// The collectors put the tree's child first again in each result.
#include "bounded_pair_queries.h"
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"
#include "physlib_tree_swapped_overlap.h"
#include "physlib_tree_overlap.h"

// Tests the other body for overlap with nearby tree children using their cached collision agents.
// The wrapper reports the tree child first and ignores the caller's stop flag.
// @retail 0x2eb170
void c_physlib_reversed_bounded_agent::get_penetrations(
	void const *tree_body, void const *other_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	physlib_tree_agent_penetrations(other_body, tree_body, input, &swapped);
}

// Tests the other body for overlap with every tree child that passes the candidate search and filter.
// The query creates no child agents. The wrapper reports the tree child first and ignores the caller's stop flag.
// @retail 0x2eb1d0
void __cdecl physlib_tree_query_penetrations_swapped(void const *tree_body, void const *other_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	physlib_tree_query_penetrations(other_body, tree_body, input, &swapped);
}

// Finds closest points between the tree's children and the other body with the cached child agents.
// The collector moves each point to the other body's surface and turns the normal towards the tree.
// @retail 0x2eb230
void c_physlib_reversed_bounded_agent::get_closest_points(
	void const *tree_body, void const *other_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector flipped(collector);
	physlib_tree_agent_closest_points(other_body, tree_body, input, &flipped);
}

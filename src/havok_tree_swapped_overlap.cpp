// @flags /O2 /GL- /GX
// When the tree is the first body, the overlap and distance tests run with the tree second.
// The collectors put the tree's child first again in each result.
#include "bounded_pair_queries.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_tree_swapped_overlap.h"
#include "havok_tree_overlap.h"

// The agent reuses the collision agents it keeps for nearby children.
// The wrapper ignores the caller's stop flag.
// @retail 0x2eb170
void c_havok_reversed_bounded_agent::get_penetrations(
	void const *tree_body, void const *other_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_tree_agent_penetrations(other_body, tree_body, input, &swapped);
}

// A direct query tests every candidate that passes the filter. The wrapper ignores the caller's stop flag.
// It creates no child agents.
// @retail 0x2eb1d0
void __cdecl havok_tree_query_penetrations_swapped(void const *tree_body, void const *other_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_tree_query_penetrations(other_body, tree_body, input, &swapped);
}

// The collector moves the point to the opposite surface and turns the normal towards the tree.
// @retail 0x2eb230
void c_havok_reversed_bounded_agent::get_closest_points(
	void const *tree_body, void const *other_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_tree_agent_closest_points(other_body, tree_body, input, &flipped);
}

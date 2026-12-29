// @flags /O2 /GL- /GX
// Tests for overlaps when a wrapped shape collection comes before a sphere. The wrapper holds a tree, and the tree
// holds the collection. The query tests that tree with the sphere first and works without an agent.
// The sphere welder is the collision agent for this pair that
// filters redundant contacts between neighboring shapes. Its own query is physlib_reversed_sphere_welder_penetrations.
// The reversed collector forwards each overlapping pair with the collection side first and ignores the caller's
// stop flag.
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_wrapped_shape_queries.h"
#include "physlib_sphere_welder_reverse_penetrations.h"
#include "physlib_tree_overlap.h"

// @retail 0x2fac70
void __cdecl physlib_sphere_welder_reverse_penetrations(void const *wrapped_body, void const *sphere_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	s_physlib_child_shape_wrapper const *wrapper = (s_physlib_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_physlib_child_query_body child(side, placement, wrapper);
	physlib_tree_query_penetrations(sphere_body, &child, input, &swapped);
}

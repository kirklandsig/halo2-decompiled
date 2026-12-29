// @flags /O2 /GL-
// Casts the first body against the tree inside the second body's wrapper. A linear cast tests a
// moving body for hits along its path. Both functions unwrap the tree and pass it on. The first
// serves the contact welder's agent for a pair of bodies. The second is the entry in the
// dispatcher's table and needs no agent.
// The tree keeps the wrapper's placement and shape key so hits still identify the same part.
#include "physlib_agent_queries.h"
#include "physlib_wrapped_shape_queries.h"
#include "physlib_welder_casts.h"
#include "physlib_tree_distance_and_cast.h"

// Casts the first body against the tree inside the second body's wrapper using the tree's agents.
// The tree updates its list of part agents for the swept bounds before the agents test the cast.
// @retail 0x2f9740
void c_physlib_tree_linear_cast::physlib_welder_agent_linear_cast(
	void const *other_body, void const *wrapper_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapper_body;
	s_physlib_child_shape_wrapper const *wrapper = (s_physlib_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_physlib_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	physlib_tree_agent_linear_cast(other_body, &child, input, collector, start_collector);
}

// Casts the first body against the tree inside the second body's wrapper with a direct query.
// The query filters parts along the path and selects a cast for each pair of shape kinds.
// @retail 0x2f9790
void __cdecl physlib_welder_linear_cast(void const *other_body, void const *wrapped_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
	physlib_tree_query_linear_cast(other_body, &child, input, collector, start_collector);
}

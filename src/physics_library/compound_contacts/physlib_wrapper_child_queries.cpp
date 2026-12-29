// @flags /O2 /GL-
// The welder's overlap and closest point queries. An agent is the object that finds the contacts of a pair of
// shapes. A welder is the agent for a tree of shapes inside a wrapper, a shape that holds one other shape. When it
// updates contacts, it discards those that neighboring shapes in the tree hide. These queries do not.
// The wrapper is the shape of the second body. Each function here builds a body for the tree inside it, with the
// wrapper's placement and key and the wrapper as its parent, and passes that body to the tree's own query.
// The two functions with agent in their names use the agents that the welder keeps for the nearby children. They fill
// that body in field by field, in another order than its constructor, to match the original's code.
// physlib_welder_query_penetrations has no agent. The closest point query without one is
// physlib_welder_query_closest_points in physlib_wrapper_proximity_filter.cpp.

#include "physlib_agent_queries.h"
#include "physlib_wrapped_shape_queries.h"
#include "physlib_wrapper_child_queries.h"
#include "physlib_tree_overlap.h"

// Uses the child agents to report overlaps with the other body. Filtered children report no hits.
// The welder brings its list of agents up to date first. The collector can stop the search after any child test.
// @retail 0x2fab30
void c_physlib_tree_penetration_query::physlib_welder_agent_penetrations(
	void const *other_body, void const *wrapper_body, void const *input, void *collector)
{
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapper_body;
	s_physlib_child_shape_wrapper const *wrapper = (s_physlib_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_physlib_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	physlib_tree_agent_penetrations(other_body, &child, input, collector);
}

// Reports overlaps with children of the wrapped tree without an agent.
// The dispatcher selects a test for each nearby child whose key passes the collision filter.
// The collector can stop the search after any child test.
// @retail 0x2fab70
void __cdecl physlib_welder_query_penetrations(
	void const *other_body, void const *wrapper_body, void const *input, void *collector)
{
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapper_body;
	s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
	physlib_tree_query_penetrations(other_body, &child, input, collector);
}

// Reports to the collector the closest points between the other body and the children of the wrapped tree, by the
// agents of the children. The welder brings its list of agents up to date first.
// @retail 0x2fabb0
void c_physlib_tree_closest_points::physlib_welder_agent_closest_points(
	void const *other_body, void const *wrapper_body, void const *input, void *collector)
{
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapper_body;
	s_physlib_child_shape_wrapper const *wrapper = (s_physlib_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_physlib_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	physlib_tree_agent_closest_points(other_body, &child, input, collector);
}

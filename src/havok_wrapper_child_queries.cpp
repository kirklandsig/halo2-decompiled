// @flags /O2 /GL-
// Havok tests overlaps and finds closest points against the tree inside the second body.
// A welder is the collision agent for this wrapped tree. It discards contacts with the other body
// that neighboring shapes in the tree hide.
// The tree inherits the wrapper's placement and key, and keeps the wrapper as its parent.
// Agent queries reuse child agents. havok_welder_query_penetrations has no agent. It dispatches a test for
// each child whose key passes the collision filter. The closest point query without an agent is
// havok_welder_query_closest_points in havok_wrapper_proximity_filter.cpp.

#include "havok_agent_queries.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_wrapper_child_queries.h"
#include "havok_tree_overlap.h"

// @retail 0x2fab30
void c_havok_tree_penetration_query::havok_welder_agent_penetrations(
	void const *other_body, void const *wrapper_body, void const *input, void *collector)
{
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)wrapper_body;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	havok_tree_agent_penetrations(other_body, &child, input, collector);
}

// @retail 0x2fab70
void __cdecl havok_welder_query_penetrations(
	void const *other_body, void const *wrapped_body, void const *input, void *collector)
{
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)wrapped_body;
	s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
	havok_tree_query_penetrations(other_body, &child, input, collector);
}

// @retail 0x2fabb0
void c_havok_tree_closest_points::havok_welder_agent_closest_points(
	void const *other_body, void const *wrapper_body, void const *input, void *collector)
{
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)wrapper_body;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	havok_tree_agent_closest_points(other_body, &child, input, collector);
}

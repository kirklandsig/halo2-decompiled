// @flags /O2 /GL-
// Both functions here unwrap the second body, whose shape is a wrapper around a tree of shapes, and pass the tree on.
// havok_welder_query_closest_points finds the closest points on that tree. havok_welder_update_filter uses the same
// tree to decide which child agents to keep under a new collision filter. A welder is the agent, the object
// that finds the contacts of a pair of shapes, for such a wrapped tree.

#include "havok_wrapped_shape_queries.h"
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"
#include "havok_wrapper_proximity_filter.h"
#include "havok_tree_distance_and_cast.h"

// Reports the closest points between the other body and the tree inside the wrapped body to the collector,
// the object that receives query hits. The tree stands in for the wrapped body as its child, in the same place.
// @retail 0x2fabf0
void __cdecl havok_welder_query_closest_points(
	s_havok_child_query_body const *other_body, s_havok_child_query_body const *wrapped_body,
	s_havok_distance_query_input const *input, void *collector)
{
	s_havok_child_query_body child(wrapped_body, wrapped_body->placement,
		(s_havok_child_shape_wrapper const *)wrapped_body->shape);
	havok_tree_query_closest_points(other_body, &child, input, collector);
}

// Unwraps the second body's tree and checks its child agents against the new collision filter.
// havok_reversed_welder_update_filter also passes the tree second when the wrapper comes first.
// @retail 0x2fac30
void c_havok_bounded_pair_agent::havok_welder_update_filter(s_havok_tree_type_view **other, s_havok_tree_body_view const *wrapper_body, s_havok_tree_filter_context const *context)
{
	s_havok_tree_body_view tree_body;
	tree_body.placement = wrapper_body->placement;
	tree_body.parent = wrapper_body;
	tree_body.shape = (s_havok_tree_collection_wrapper const *)wrapper_body->shape->inner;
	tree_body.key = wrapper_body->key;
	havok_tree_agent_update_filter(other, &tree_body, context);
}

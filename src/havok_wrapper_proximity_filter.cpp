// @flags /O2 /GL-
// The welder's closest point query and its update for a new collision filter. Both functions here unwrap the second
// body, whose shape is a wrapper around a tree of shapes, and pass the tree on.
// havok_welder_query_closest_points finds the closest points on that tree. havok_welder_update_filter uses the same
// tree to decide which child agents to keep under a new collision filter. A welder is the agent, the object
// that finds the contacts of a pair of shapes, for such a wrapped tree.

#include "havok_wrapped_shape_queries.h"
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"
#include "havok_wrapper_proximity_filter.h"
#include "havok_tree_distance_and_cast.h"

// Reports the closest points between the other body and the tree inside the wrapper to the collector,
// the object that receives query hits. The tree takes the place of the wrapper, with the same placement and key.
// @retail 0x2fabf0
void __cdecl havok_welder_query_closest_points(
	s_havok_child_query_body const *other_body, s_havok_child_query_body const *wrapper_body,
	s_havok_distance_query_input const *input, void *collector)
{
	s_havok_child_query_body child(wrapper_body, wrapper_body->placement,
		(s_havok_child_shape_wrapper const *)wrapper_body->shape);
	havok_tree_query_closest_points(other_body, &child, input, collector);
}

// Checks the child agents of the wrapped tree against the new collision filter.
// other points to the first field of the other body, which holds its shape pointer.
// havok_reversed_welder_update_filter does the same for a pair with the wrapper first.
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

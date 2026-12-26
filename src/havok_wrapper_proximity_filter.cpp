// @flags /O2 /GL-
// Havok unwraps the second body to find the closest points on its tree of shapes.
// Filter updates use the same tree to decide which child agents to keep.

#include "havok_wrapped_shape_queries.h"
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"
#include "havok_wrapper_proximity_filter.h"
#include "havok_tree_distance_and_cast.h"

// @retail 0x2fabf0
void __cdecl havok_welder_query_closest_points(
	s_havok_child_query_body const *other_body, s_havok_child_query_body const *wrapped_body,
	s_havok_distance_query_input const *input, void *collector)
{
	s_havok_child_query_body child(wrapped_body, wrapped_body->placement,
		(s_havok_child_shape_wrapper const *)wrapped_body->shape);
	havok_tree_query_closest_points(other_body, &child, input, collector);
}

// The outer wrapper contains the tree, which in turn contains the child collection.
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

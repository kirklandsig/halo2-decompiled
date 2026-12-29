// @flags /O2 /GL-
// The welder's closest point query and its update for a new collision filter. Both functions here unwrap the second
// body, whose shape is a wrapper around a tree of shapes, and pass the tree on.
// physlib_welder_query_closest_points finds the closest points on that tree. physlib_welder_update_filter uses the same
// tree to decide which child agents to keep under a new collision filter. A welder is the agent, the object
// that finds the contacts of a pair of shapes, for such a wrapped tree.

#include "physlib_wrapped_shape_queries.h"
#include "physlib_bounded_pair_agent.h"
#include "physlib_tree_agent_filter.h"
#include "physlib_wrapper_proximity_filter.h"
#include "physlib_tree_distance_and_cast.h"

// Reports the closest points between the other body and the tree inside the wrapper to the collector,
// the object that receives query hits. The tree takes the place of the wrapper, with the same placement and key.
// It keeps the wrapper body as its parent.
// @retail 0x2fabf0
void __cdecl physlib_welder_query_closest_points(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapper_body,
	s_physlib_distance_query_input const *input, void *collector)
{
	s_physlib_child_query_body child(wrapper_body, wrapper_body->placement,
		(s_physlib_child_shape_wrapper const *)wrapper_body->shape);
	physlib_tree_query_closest_points(other_body, &child, input, collector);
}

// Checks the child agents of the wrapped tree against the new collision filter.
// other points to the first field of the other body, which holds its shape pointer.
// physlib_reversed_welder_update_filter does the same for a pair with the wrapper first.
// @retail 0x2fac30
void c_physlib_bounded_pair_agent::physlib_welder_update_filter(s_physlib_tree_type_view **other, s_physlib_tree_body_view const *wrapper_body, s_physlib_tree_filter_context const *context)
{
	s_physlib_tree_body_view tree_body;
	tree_body.placement = wrapper_body->placement;
	tree_body.parent = wrapper_body;
	tree_body.shape = (s_physlib_tree_collection_wrapper const *)wrapper_body->shape->inner;
	tree_body.key = wrapper_body->key;
	physlib_tree_agent_update_filter(other, &tree_body, context);
}

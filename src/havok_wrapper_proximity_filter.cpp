// @flags /O2 /GL-
// Havok unwraps the second body to find the closest points on its tree of shapes.
// Filter updates use the same tree to decide which child agents to keep.

#include "havok_wrapped_shape_queries.h"
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"
#include "havok_wrapper_proximity_filter.h"
#include "havok_tree_distance_and_cast.h"

// @retail 0x2fabf0
void __cdecl havok_welder_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector)
{
	s_havok_child_query_body child(b, b->placement, (s_havok_child_shape_wrapper const *)b->shape);
	havok_tree_query_closest_points(a, &child, input, collector);
}

// The tree agent checks its children against the new filter. When the wrapper is first,
// havok_reversed_welder_update_filter supplies the same tree with the arguments reversed.
// @retail 0x2fac30
void c_havok_bounded_pair_agent::havok_welder_update_filter(s_havok_tree_type_view **other, s_havok_tree_body_view const *description, s_havok_tree_filter_context const *context)
{
	s_havok_tree_body_view wrapped;
	wrapped.placement = description->placement;
	wrapped.parent = description;
	wrapped.shape = (s_havok_tree_collection_wrapper const *)description->shape->inner;
	wrapped.key = description->key;
	havok_tree_agent_update_filter(other, &wrapped, context);
}

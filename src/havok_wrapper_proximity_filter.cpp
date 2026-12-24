// @flags /O2 /GL-
// Havok (third-party physics library): a query of a shape holding a tree of
// parts against the child of a wrapping shape, into the caller's collector.
#include "havok_wrapped_shape_queries.h"
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"

// Finds closest points against the child of the second shape and forwards them to the collector.
// @retail 0x2fabf0
void __cdecl havok_welder_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector)
{
	s_havok_child_query_body child(b, b->placement, (s_havok_child_shape_wrapper const *)b->shape);
	havok_tree_query_closest_points(a, &child, input, collector);
}

// the same as havok_reversed_welder_update_filter with the two sides the other way round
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

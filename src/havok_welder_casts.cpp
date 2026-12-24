// @flags /O2 /GL-
// The welder casts the first body against the tree inside the second body's wrapper.
// The tree keeps the wrapper's placement and shape key so hits still identify the same part.
#include "havok_agent_queries.h"
#include "havok_wrapped_shape_queries.h"

void __cdecl havok_tree_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// The tree updates its list of part agents for the swept bounds before the agents test the cast.
// @retail 0x2f9740
void c_havok_tree_linear_cast::havok_welder_agent_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)b;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	havok_tree_agent_linear_cast(a, &child, input, collector, second_collector);
}

// The direct query filters parts along the path and selects a cast for each pair of shape kinds.
// @retail 0x2f9790
void __cdecl havok_welder_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)b;
	s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
	havok_tree_query_linear_cast(a, &child, input, collector, second_collector);
}

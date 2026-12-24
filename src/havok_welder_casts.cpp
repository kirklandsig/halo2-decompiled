// @flags /O2 /GL-
// Havok (third-party physics library): queries between the two sides of a
// pair passed on to the function that runs them, with the sides changed.
#include "havok_agent_queries.h"
#include "havok_wrapped_shape_queries.h"

void __cdecl havok_tree_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// the query with the second side replaced by the child of the shape that wraps it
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

// the query with the second side replaced by the child of the shape that wraps it
// @retail 0x2f9790
void __cdecl havok_welder_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)b;
	s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
	havok_tree_query_linear_cast(a, &child, input, collector, second_collector);
}

// @flags /O2 /GL- /GX
// The tree agent needs the unwrapped tree second. When the first body wraps the tree,
// the convex welder swaps the bodies and reverses the cast direction.
#include "havok_agent_queries.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_reversed_cast.h"

// Uses the tree agent to cast the convex body through the wrapped tree in the opposite direction.
// The collectors restore the caller's frame and body order and reverse the normals. The optional second
// collector shifts starting contacts by the original displacement times their signed separation.
// @retail 0x2f9f20
void c_havok_tree_linear_cast::havok_reversed_convex_welder_cast(
	void const *wrapper_body, void const *convex_body, void const *input, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)wrapper_body;
	if (start_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, start_collector);
		s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
		havok_tree_agent_linear_cast(convex_body, &child, &swapped, &first, &second);
	}
	else
	{
		s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
		havok_tree_agent_linear_cast(convex_body, &child, &swapped, &first, 0);
	}
}

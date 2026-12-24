// @flags /O2 /GL- /GX
// Havok (third-party physics library): a second copy of havok_reversed_convex_welder_cast's query with the first side
// replaced by the child of the shape that wraps it, and the two sides the
// other way round.
#include "havok_agent_queries.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_reversed_cast.h"

// the query with the first side replaced by the child of the shape that wraps
// it, and the two sides the other way round: its direction turned around, and
// each collector wrapped in one that turns its results back
// @retail 0x2fb790
void c_havok_tree_linear_cast::havok_reversed_sphere_welder_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)a;
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
		havok_tree_agent_linear_cast(b, &child, &swapped, &first, &second);
	}
	else
	{
		s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
		havok_tree_agent_linear_cast(b, &child, &swapped, &first, 0);
	}
}

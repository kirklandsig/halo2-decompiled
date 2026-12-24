// @flags /O2 /GL- /GX
// Havok (third-party physics library): a query of a shape holding a tree of
// parts against the child of a wrapping shape, into a collector of the
// nearest result; and a query with the child of a wrapping shape and the
// other side the other way round.
#include "havok_wrapped_shape_queries.h"
#include "havok_reversed_cast.h"
#include "havok_flip_collectors.h"

void __cdecl havok_tree_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// Finds closest points on the wrapped tree with the bodies reversed and flips the hits back.
// @retail 0x2f9950
void __cdecl havok_welder_reverse_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value)
{
	/* the caller's collector, wrapped in the one that turns what the
	   swapped query finds back (retail table 0x412970) */
	c_havok_flip_point_collector collector((c_havok_collision_point_collector *)value);
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	havok_tree_query_closest_points(b, &child, input, &collector);
}

// the query with the first side replaced by the child of the shape that wraps
// it, and the two sides the other way round: its direction turned around, and
// each collector wrapped in one that turns its results back
// @retail 0x2f99d0
void __cdecl havok_welder_reverse_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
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
		havok_tree_query_linear_cast(b, &child, &swapped, &first, &second);
	}
	else
	{
		s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
		havok_tree_query_linear_cast(b, &child, &swapped, &first, 0);
	}
}

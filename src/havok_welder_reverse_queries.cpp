// @flags /O2 /GL- /GX
// The contact welder handles distance and sweep queries with the wrapped tree first.
// The tree search takes the child of the wrapper as its second body.
#include "havok_wrapped_shape_queries.h"
#include "havok_reversed_cast.h"
#include "havok_flip_collectors.h"

void __cdecl havok_tree_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// The value argument points to the caller's collector. Each hit moves along its normal
// to the opposite body, and the normal reverses. The tree search uses the caller's
// updated distance limit for subsequent hits.
// @retail 0x2f9950
void __cdecl havok_welder_reverse_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value)
{
	/* The original uses the point collector table at 0x412970. */
	c_havok_flip_point_collector collector((c_havok_collision_point_collector *)value);
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	havok_tree_query_closest_points(b, &child, input, &collector);
}

// Swapping the bodies reverses the cast direction. Both collectors use the original direction
// to put hits back in the caller's frame. The optional second collector gets contacts at the start.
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

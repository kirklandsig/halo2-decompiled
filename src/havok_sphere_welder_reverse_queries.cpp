// @flags /O2 /GL- /GX
// The sphere welder handles closest point queries and linear casts with the collection first
// by querying its child tree with the sphere first.
#include "havok_wrapped_shape_queries.h"
#include "havok_reversed_cast.h"
#include "havok_flip_collectors.h"

void __cdecl havok_tree_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// The value argument points to the caller's collector. The wrapper swaps the bodies, moves each
// contact point along the normal to the other body and reverses the normal before forwarding the hit.
// @retail 0x2facf0
void __cdecl havok_sphere_welder_reverse_proximity(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value)
{
	/* The point collector uses the table at 0x412970 in the original. */
	c_havok_flip_point_collector collector((c_havok_collision_point_collector *)value);
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	havok_tree_query_closest_points(b, &child, input, &collector);
}

// The cast runs in the opposite direction. Both collectors use the original direction to report hits
// in the caller's frame.
// @retail 0x2fad70
void __cdecl havok_sphere_welder_reverse_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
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

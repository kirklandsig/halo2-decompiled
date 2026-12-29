// @flags /O2 /GL- /GX
// Handles distance and sweep queries for the contact welder when the wrapped tree comes first.
// The welder drops contacts hidden by neighboring parts when it updates contacts.
// These queries use the ordinary tree search without that test.
// The tree search takes the child of the wrapper as its second body.
#include "physlib_wrapped_shape_queries.h"
#include "physlib_reversed_cast.h"
#include "physlib_flip_collectors.h"
#include "physlib_welder_reverse_queries.h"
#include "physlib_tree_distance_and_cast.h"

// Finds closest points between the wrapped tree's children and the other body.
// The flip collector moves each hit along its normal to the opposite body, reverses the normal
// and copies back the caller's distance limit after forwarding the hit.
// @retail 0x2f9950
void __cdecl physlib_welder_reverse_closest_points(s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body, s_physlib_distance_query_input const *input, long point_collector)
{
	c_physlib_flip_point_collector collector((c_physlib_collision_point_collector *)point_collector);
	s_physlib_child_query_body child(wrapped_body, wrapped_body->placement, (s_physlib_child_shape_wrapper const *)wrapped_body->shape);
	physlib_tree_query_closest_points(other_body, &child, input, &collector);
}

// Tests a sweep of the wrapped tree against the other body.
// The tree query casts the other body in the opposite direction. Both collectors use the
// original direction to put hits back in the caller's frame. They shift each point by the original
// displacement times the fourth component of its position. For a hit along the path that is the
// path fraction. For a starting contact, which goes to the optional second collector, it is the
// signed separation.
// @retail 0x2f99d0
void __cdecl physlib_welder_reverse_linear_cast(void const *wrapped_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query swapped;
	physlib_pair_reverse_cast_query(&swapped, query);
	c_physlib_flip_cast_collector reversed_collector(query->displacement, collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	if (start_collector)
	{
		c_physlib_flip_cast_collector reversed_start_collector(query->displacement, start_collector);
		s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
		physlib_tree_query_linear_cast(other_body, &child, &swapped, &reversed_collector, &reversed_start_collector);
	}
	else
	{
		s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
		physlib_tree_query_linear_cast(other_body, &child, &swapped, &reversed_collector, 0);
	}
}

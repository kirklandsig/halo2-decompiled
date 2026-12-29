// @flags /O2 /GL- /GX
// These closest point queries and linear casts handle a wrapped collection followed by a sphere.
// The wrapper holds a tree, and the tree holds the collection.
// The queries work without an agent and test that tree with the sphere first.
// The sphere welder is the agent for this pair. It filters out duplicate contacts between neighboring shapes.
// Its own cast is in physlib_sphere_welder_agent_cast.cpp.
#include "physlib_wrapped_shape_queries.h"
#include "physlib_reversed_cast.h"
#include "physlib_flip_collectors.h"
#include "physlib_sphere_welder_reverse_queries.h"
#include "physlib_tree_distance_and_cast.h"

// Finds the closest points between the sphere and the tree inside the wrapper.
// The collector restores the caller's body order, moves each contact point along the normal to the sphere
// and reverses the normal before forwarding the hit.
// @retail 0x2facf0
void __cdecl physlib_sphere_welder_reverse_proximity(s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *sphere_body, s_physlib_distance_query_input const *input, long output_collector)
{
	// The dispatcher passes the point collector address as a word.
	c_physlib_flip_point_collector collector((c_physlib_collision_point_collector *)output_collector);
	s_physlib_child_query_body child(wrapped_body, wrapped_body->placement, (s_physlib_child_shape_wrapper const *)wrapped_body->shape);
	physlib_tree_query_closest_points(sphere_body, &child, input, &collector);
}

// Casts the sphere against the tree inside the wrapper in the opposite direction.
// To report hits in the caller's frame, the hit collector moves each point by the original displacement times
// the hit fraction. It also reverses the normal and swaps the bodies back.
// The optional start collector does the same with the signed gap in place of the fraction.
// @retail 0x2fad70
void __cdecl physlib_sphere_welder_reverse_cast(void const *wrapped_body, void const *sphere_body, void const *input, void *collector, void *start_collector)
{
	// The generic cast supplies a path and a body whose shape wraps the tree.
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query swapped;
	physlib_pair_reverse_cast_query(&swapped, query);
	c_physlib_flip_cast_collector hit_collector(query->displacement, collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	if (start_collector)
	{
		c_physlib_flip_cast_collector start_contact_collector(query->displacement, start_collector);
		s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
		physlib_tree_query_linear_cast(sphere_body, &child, &swapped, &hit_collector, &start_contact_collector);
	}
	else
	{
		s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
		physlib_tree_query_linear_cast(sphere_body, &child, &swapped, &hit_collector, 0);
	}
}

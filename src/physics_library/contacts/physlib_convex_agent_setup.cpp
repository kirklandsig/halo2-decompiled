// @flags /O2 /GL- /GX
// Sets up a convex pair agent and provides its sweep of the first shape past the second.
// The agent keeps the search state, separating direction, distance and up to four contacts between queries.
#include "physlib_convex_pair.h"
#include "physlib_shape_type_names.h"

#define k_physlib_no_cached_separation -1.0f

// Initializes the convex pair agent's search in the first shape's frame, with no cached contacts or separation.
// The first shape contributes one support vertex, the vertex that lies farthest along a chosen direction.
// On the second side a triangle contributes all three corners and any other shape one support vertex.
// @retail 0x2ee2e0
c_physlib_convex_pair_agent::c_physlib_convex_pair_agent(s_physlib_transform_agent_side const *first, s_physlib_transform_agent_side const *second, long contact_owner) :
	c_physlib_pair_agent_with_contact_manager(contact_owner)
{
	s_physlib_transform_wrapper_view const *first_shape = first->shape;
	s_physlib_transform_wrapper_view const *second_shape = second->shape;
	// The placement stores the same axes and translation as a query transform.
	c_query_transform transform;
	transform.inverse_product((c_query_transform const *)&first->placement->transform,
		(c_query_transform const *)&second->placement->transform);
	// The pair receives shape pointers through the wrapper interface. The search needs their type and support vertices.
	if (((c_physlib_shape_type_view *)second_shape)->type() == _physlib_shape_type_triangle)
	{
		state.physlib_convex_start_triangle_search((c_physlib_pair_support_shape const *)first_shape,
			(s_physlib_pair_search_triangle const *)second_shape, &transform);
	}
	else
	{
		state.start((c_physlib_pair_support_shape const *)first_shape, (c_physlib_pair_support_shape const *)second_shape, &transform);
	}
	// The count is cleared through a reference to match the original's code.
	long &contact_count_ref = contact_count;
	contact_count_ref = 0;
	separation_distance = k_physlib_no_cached_separation;
}

// Sweeps the first shape past the second and reports the fraction of travel at contact
// to the first collector. The optional second collector receives the nearest contact
// below tolerance at the starting position, with its signed separation.
void c_physlib_convex_pair_agent::cast_pair(void const *first_body, void const *second_body, void const *input,
	void *hit_collector, void *start_collector)
{
	physlib_pair_agent_linear_cast(first_body, second_body, input, hit_collector, start_collector);
}

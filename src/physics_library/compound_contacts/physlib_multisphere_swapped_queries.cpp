// @flags /O2 /GL- /GX
// Overlap, closest point and cast queries for a pair with the multisphere second. They run without a collision agent.
// Each query puts the multisphere first for the sphere tests. The collectors restore the
// original body order and the direction of the contact normals.

#include "physlib_multisphere_agents.h"

extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

// Tests each sphere for overlap with the other body and reports pairs in the caller's order.
// The flip collector forwards each pair but does not copy back the caller's stop flag.
// @retail 0x2e8880
void __cdecl physlib_multisphere_query_penetrations_swapped(s_physlib_child_query_body const *other_body,
	s_physlib_transform_agent_side const *multisphere_body, s_physlib_dispatch *const *input, c_physlib_collision_body_pair_collector *collector)
{
	c_physlib_flip_body_pair_collector flipped(collector);
	physlib_multisphere_query_penetrations(multisphere_body, other_body, input, &flipped);
}

// Reports the closest points with the bodies in the caller's order.
// The flip collector moves each point along its normal by the signed separation, then reverses the normal.
// @retail 0x2e88e0
void __cdecl physlib_multisphere_query_closest_points_swapped(s_physlib_child_query_body const *other_body,
	s_physlib_transform_agent_side const *multisphere_body, s_physlib_dispatch *const *input, c_physlib_collision_point_collector *collector)
{
	c_physlib_flip_point_collector flipped(collector);
	physlib_multisphere_query_closest_points(multisphere_body, other_body, input, &flipped);
}

// Casts the other body against the multisphere by moving the multisphere along the reverse path.
// The hit collector adds the original displacement times the hit fraction to the hit position.
// The optional collector for initial contacts uses signed separation instead of the hit fraction.
// The address of header.dispatcher passes the whole cast query, including the reversed displacement.
// @retail 0x2e8940
void __cdecl physlib_multisphere_query_linear_cast_swapped(s_physlib_child_query_body const *other_body,
	s_physlib_transform_agent_side const *multisphere_body, s_physlib_linear_cast_query const *input, c_physlib_collision_point_collector *collector, c_physlib_collision_point_collector *start_collector)
{
	s_physlib_linear_cast_query flipped_input;
	flipped_input.header = input->header;
	flipped_input.minimum_approach = input->minimum_approach;
	flipped_input.extra_tolerance = input->extra_tolerance;
	flipped_input.displacement = _mm_xor_ps(input->displacement, *(const __m128 *)g_physlib_vector_sign_mask);
	c_physlib_flip_cast_collector flipped(input->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector flipped_start(input->displacement, start_collector);
		physlib_multisphere_query_linear_cast(multisphere_body, other_body,
			&flipped_input.header.dispatcher, &flipped, &flipped_start);
	}
	else
	{
		physlib_multisphere_query_linear_cast(multisphere_body, other_body, &flipped_input.header.dispatcher, &flipped, 0);
	}
}

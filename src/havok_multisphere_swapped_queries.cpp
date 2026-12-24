// @flags /O2 /GL- /GX
// Havok (third-party physics library): the multisphere queries against
// another shape, run the other way round with the collector flipped so that
// what they find is seen from the original side.
#include "havok_multisphere_agents.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// Tests for overlap with a multisphere as the second shape and restores the pair order.
// @retail 0x2e8880
void __cdecl havok_multisphere_query_penetrations_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_body_pair_collector *collector)
{
	c_havok_flip_body_pair_collector flipped(collector);
	havok_multisphere_query_penetrations(b, a, input, &flipped);
}

// Finds closest points with a multisphere as the second shape and turns the results back.
// @retail 0x2e88e0
void __cdecl havok_multisphere_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_point_collector *collector)
{
	c_havok_flip_point_collector flipped(collector);
	havok_multisphere_query_closest_points(b, a, input, &flipped);
}

// Casts with a multisphere as the second shape, reversing the path and turning hits back.
// @retail 0x2e8940
void __cdecl havok_multisphere_query_linear_cast_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_linear_cast_query const *input, c_havok_collision_point_collector *collector, c_havok_collision_point_collector *start_collector)
{
	s_havok_linear_cast_query flipped_input;
	flipped_input.collision = input->collision;
	flipped_input.minimum_approach = input->minimum_approach;
	flipped_input.path_length = input->path_length;
	flipped_input.path = _mm_xor_ps(input->path, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_flip_cast_collector flipped(input->path, collector);
	if (start_collector)
	{
		c_havok_flip_cast_collector flipped_start(input->path, start_collector);
		havok_multisphere_query_linear_cast(b, a, &flipped_input.collision.dispatcher, &flipped, &flipped_start);
	}
	else
	{
		havok_multisphere_query_linear_cast(b, a, &flipped_input.collision.dispatcher, &flipped, 0);
	}
}

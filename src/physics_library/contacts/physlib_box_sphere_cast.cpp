// @flags /O2 /GL- /GX
// Closest points, casts and contacts of a box and a sphere, in that order. Each runs the query for a sphere and a box
// with the two sides swapped and turns the results back.
#include "sphere_box_pair.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"
#include "physlib_box_sphere_cast.h"
#include "physlib_pair_linear_cast.h"
#include "physlib_sphere_box_queries.h"

// Passes the contact of a box and a sphere to the collector, for a pair that has no agent.
// @retail 0x2f2640
void __cdecl physlib_box_sphere_closest_points(void const *box_body, void const *sphere_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector flipped(collector);
	physlib_sphere_box_closest_points(sphere_body, box_body, input, &flipped);
}

// Casts a box along the direction of the input against a sphere. The sides are swapped, so the direction is
// reversed too. The optional start collector receives contacts below the input tolerance even on a miss.
// Their points shift by the original displacement times the signed separation.
// @retail 0x2f26a0
void __cdecl physlib_box_sphere_linear_cast(void const *box_body, void const *sphere_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query swapped;
	physlib_pair_reverse_cast_query(&swapped, query);
	c_physlib_flip_cast_collector flipped_collector(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector flipped_start_collector(query->displacement, start_collector);
		physlib_pair_linear_cast(sphere_body, box_body, &swapped, &flipped_collector, &flipped_start_collector);
	}
	else
	{
		physlib_pair_linear_cast(sphere_body, box_body, &swapped, &flipped_collector, 0);
	}
}

// Updates the pair's contact and reverses the normal of any hit the update adds.
// Earlier hits in the collector keep their normals.
// @retail 0x2f27a0
void c_physlib_box_sphere_agent::process_contacts(void const *box_body, void const *sphere_body, void const *input, s_physlib_collision_output *collector)
{
	int i = collector->points->count;
	physlib_sphere_box_agent_update(sphere_body, box_body, input, collector);
	for (; i < collector->points->count; i++)
	{
		__m128 *normal = &collector->points->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}

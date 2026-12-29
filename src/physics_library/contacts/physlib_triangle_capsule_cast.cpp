// @flags /O2 /GL- /GX
// With the triangle first, the closest point query, linear cast and contact update exchange the shapes
// because the tests expect the capsule first. The reported normals point from the capsule to the triangle.
#include "physlib_capsule_triangle.h"
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"
#include "physlib_triangle_capsule_cast.h"
#include "physlib_pair_linear_cast.h"
#include "physlib_capsule_triangle_queries.h"

// Reports the closest contact between the triangle and the capsule if its separation is below the query
// tolerance. The test finds up to two contacts, as a rule one for each end of the capsule, and keeps the closer.
// The collector moves the point from the triangle to the capsule along the contact normal.
// @retail 0x2f78b0
void __cdecl physlib_triangle_capsule_closest_points(void const *triangle_body, void const *capsule_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector flipped(collector);
	physlib_capsule_triangle_closest_points(capsule_body, triangle_body, input, &flipped);
}

// Sweeps the triangle against the capsule by moving the capsule in the opposite direction.
// Both collectors use the original displacement to adjust hit positions. The optional second
// collector receives the closest starting contact within tolerance and scales the displacement by its signed separation.
// @retail 0x2f7910
void __cdecl physlib_triangle_capsule_linear_cast(void const *triangle_body, void const *capsule_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query swapped;
	physlib_pair_reverse_cast_query(&swapped, query);
	c_physlib_flip_cast_collector first(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector second(query->displacement, start_collector);
		physlib_pair_linear_cast(capsule_body, triangle_body, &swapped, &first, &second);
	}
	else
	{
		physlib_pair_linear_cast(capsule_body, triangle_body, &swapped, &first, 0);
	}
}

// Appends up to three contacts to the collision output. Only their normals change sign, so earlier
// hits in the same array keep their original orientation.
// @retail 0x2f7a10
void c_physlib_triangle_capsule_agent::process_contacts(
	void const *triangle_body, void const *capsule_body, void const *input, s_physlib_collision_output *output)
{
	int i = output->points->count;
	physlib_capsule_triangle_agent_update(capsule_body, triangle_body, input, output);
	for (; i < output->points->count; i++)
	{
		__m128 *normal = &output->points->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}

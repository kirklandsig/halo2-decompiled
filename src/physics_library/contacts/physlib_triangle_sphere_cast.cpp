// @flags /O2 /GL- /GX
// The physics library tests a triangle against a sphere by giving the sphere to the collision routines first. The
// results must describe the original pair, with the normal pointing from sphere to triangle.
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"
#include "physlib_sphere_triangle.h"
#include "physlib_triangle_sphere_cast.h"
#include "physlib_pair_linear_cast.h"
#include "physlib_sphere_triangle_closest.h"

// Reports a closest point on the sphere when its signed separation from the triangle is below tolerance.
// The reversed collector moves the point from the triangle to the sphere by that separation along the normal,
// then reverses the normal and passes the point on to collector.
// @retail 0x2f18f0
void __cdecl physlib_triangle_sphere_closest_points(void const *triangle_body, void const *sphere_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector flipped(collector);
	physlib_sphere_triangle_closest_points(sphere_body, triangle_body, input, &flipped);
}

// Finds when the moving triangle hits the sphere and reports the hits to collector.
// Moving the sphere in the opposite direction gives the same relative motion as sweeping the triangle.
// A reversed collector turns each hit back for the caller. The one for collector adds the triangle's displacement
// times the hit fraction to the hit position.
// The cast adds an extra tolerance to the one in input for its own search. The optional start_collector gets only
// the closest starting contact, and only if its separation is below the tolerance in input alone.
// Its position shifts by the triangle's displacement times the signed separation.
// @retail 0x2f1950
void __cdecl physlib_triangle_sphere_linear_cast(void const *triangle_body, void const *sphere_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query swapped;
	physlib_pair_reverse_cast_query(&swapped, query);
	c_physlib_flip_cast_collector first(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector second(query->displacement, start_collector);
		physlib_pair_linear_cast(sphere_body, triangle_body, &swapped, &first, &second);
	}
	else
	{
		physlib_pair_linear_cast(sphere_body, triangle_body, &swapped, &first, 0);
	}
}

// Updates the contact between the triangle and the sphere and reverses its normal in the collision output.
// The output can already hold contacts from other pairs. They stay intact.
// @retail 0x2f1a50
void c_physlib_triangle_sphere_agent::process_contacts(void const *triangle_body, void const *sphere_body, void const *input, s_physlib_collision_output *output)
{
	int i = output->points->count;
	c_physlib_sphere_triangle_agent::process_contacts(sphere_body, triangle_body, input, output);
	for (; i < output->points->count; i++)
	{
		__m128 *normal = &output->points->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}

// @flags /O2 /GL- /GX
// Havok tests a triangle against a sphere by giving the sphere to the collision routines first.
// The results must describe the original pair, with the normal pointing from sphere to triangle.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_sphere_triangle.h"
#include "havok_triangle_sphere_cast.h"
#include "havok_pair_linear_cast.h"
#include "havok_sphere_triangle_closest.h"

// Reports a closest point on the sphere when its signed separation from the triangle is below tolerance.
// The collector moves the point from the triangle to the sphere by that separation along the normal,
// then reverses the normal.
// @retail 0x2f18f0
void __cdecl havok_triangle_sphere_closest_points(void const *triangle_body, void const *sphere_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_sphere_triangle_closest_points(sphere_body, triangle_body, input, &flipped);
}

// Finds when the moving triangle hits the sphere.
// Moving the sphere in the opposite direction gives the same relative motion as sweeping the triangle.
// The main collector adds the triangle's displacement times the hit fraction to the hit position.
// Only the closest starting contact below the original tolerance goes to the optional collector.
// Its position shifts by the triangle's displacement times the signed separation.
// @retail 0x2f1950
void __cdecl havok_triangle_sphere_linear_cast(void const *triangle_body, void const *sphere_body, void const *input, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (start_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, start_collector);
		havok_pair_linear_cast(sphere_body, triangle_body, &swapped, &first, &second);
	}
	else
	{
		havok_pair_linear_cast(sphere_body, triangle_body, &swapped, &first, 0);
	}
}

// Updates the contacts between the triangle and the sphere and reverses the new contact normals.
// Earlier contacts in the collector stay intact.
// @retail 0x2f1a50
void c_havok_triangle_sphere_agent::process_contacts(void const *triangle_body, void const *sphere_body, void const *input, s_havok_collision_output *collector)
{
	int i = collector->points->count;
	c_havok_sphere_triangle_agent::process_contacts(sphere_body, triangle_body, input, collector);
	for (; i < collector->points->count; i++)
	{
		__m128 *normal = &collector->points->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}

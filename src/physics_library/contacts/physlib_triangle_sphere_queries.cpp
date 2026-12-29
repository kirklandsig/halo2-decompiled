// @flags /O2 /GL- /GX
// The sphere tests take the triangle second. The collectors swap the bodies back so the caller
// sees the triangle first in each overlap or closest point report.
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"
#include "physlib_sphere_triangle.h"
#include "physlib_triangle_sphere_queries.h"
#include "physlib_sphere_triangle_penetrations.h"

// Reports the pair if the sphere's center is closer to the triangle than the sum of the two
// collision radii. The agent reuses the triangle's edge and area measures to compute the
// three corner weights for the center's projection.
// @retail 0x2f17d0
void c_physlib_triangle_sphere_agent::get_penetrations(void const *triangle_body, void const *sphere_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	c_physlib_sphere_triangle_agent::get_penetrations(sphere_body, triangle_body, input, &swapped);
}

// Reports the pair if the sphere's center is closer to the triangle than the sum of the two radii.
// Without an agent to cache them, the test computes the triangle's edge and area measures on each call.
// @retail 0x2f1830
void __cdecl physlib_triangle_sphere_penetrations(void const *triangle_body, void const *sphere_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	physlib_sphere_triangle_penetrations(sphere_body, triangle_body, input, &swapped);
}

// Reports the closest point on the sphere when the gap to the triangle is below the query tolerance.
// The normal faces the triangle.
// @retail 0x2f1890
void c_physlib_triangle_sphere_agent::get_closest_points(void const *triangle_body, void const *sphere_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector flipped(collector);
	c_physlib_sphere_triangle_agent::get_closest_points(sphere_body, triangle_body, input, &flipped);
}

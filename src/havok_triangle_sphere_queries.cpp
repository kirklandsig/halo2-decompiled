// @flags /O2 /GL- /GX
// The sphere tests take the triangle second. The collectors swap the bodies back so the caller
// sees the triangle first in each overlap or closest point report.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_sphere_triangle.h"

void __cdecl havok_sphere_triangle_penetrations(void const *a, void const *b, void const *input, void *collector);

// The agent reuses the triangle's barycentric terms to test whether the centre is closer to
// the triangle than the sum of the two collision radii.
// @retail 0x2f17d0
void c_havok_triangle_sphere_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	c_havok_sphere_triangle_agent::get_penetrations(b, a, input, &swapped);
}

// Without an agent, the overlap test computes the triangle's terms on each call.
// @retail 0x2f1830
void __cdecl havok_triangle_sphere_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_sphere_triangle_penetrations(b, a, input, &swapped);
}

// The collector reports the point on the sphere with its normal facing the triangle.
// @retail 0x2f1890
void c_havok_triangle_sphere_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	c_havok_sphere_triangle_agent::get_closest_points(b, a, input, &flipped);
}

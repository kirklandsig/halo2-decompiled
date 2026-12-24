// @flags /O2 /GL- /GX
// Collision tests for a set of spheres take the triangle second. When the triangle comes first,
// the collectors restore the caller's body order before reporting overlaps and closest points.
#include "havok_multisphere_triangle.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_multisphere_triangle_penetrations(void const *a, void const *b, void const *input, void *collector);

// The agent reuses the triangle's barycentric terms and reports the pair on the first overlapping sphere.
// @retail 0x2f8620
void c_havok_triangle_multisphere_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_multisphere_triangle_test_overlap(b, a, input, &swapped);
}

// Without an agent, the overlap test computes the triangle's terms once for the entire set.
// @retail 0x2f8680
void __cdecl havok_triangle_multisphere_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_multisphere_triangle_penetrations(b, a, input, &swapped);
}

// Each sphere within tolerance contributes a point on its surface with a normal towards the triangle.
// @retail 0x2f86e0
void c_havok_triangle_multisphere_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_multisphere_triangle_collect_contacts(b, a, input, &flipped);
}

// @flags /O2 /GL- /GX
// Collision tests for a set of spheres take the triangle second. When the triangle comes first,
// the collectors restore the caller's body order before reporting overlaps and closest points.
#include "havok_multisphere_triangle.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_triangle_multisphere_queries.h"
#include "havok_multisphere_triangle_penetrations.h"

// Reports the pair once, on the first sphere that overlaps the triangle.
// The agent reuses the triangle's edge and area measures to compute the three corner weights
// for each sphere center.
// @retail 0x2f8620
void c_havok_triangle_multisphere_agent::get_penetrations(void const *triangle_body, void const *multisphere_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_multisphere_triangle_test_overlap(multisphere_body, triangle_body, input, &swapped);
}

// Reports the pair once, on the first sphere that overlaps the triangle.
// Without an agent to cache them, the test computes the triangle's edge and area measures
// once for the entire set.
// @retail 0x2f8680
void __cdecl havok_triangle_multisphere_penetrations(void const *triangle_body, void const *multisphere_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_multisphere_triangle_penetrations(multisphere_body, triangle_body, input, &swapped);
}

// Reports a closest point on each sphere whose signed separation from the triangle is below tolerance.
// The normal points from the sphere toward the triangle.
// @retail 0x2f86e0
void c_havok_triangle_multisphere_agent::get_closest_points(void const *triangle_body, void const *multisphere_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_multisphere_triangle_get_closest_points(multisphere_body, triangle_body, input, &flipped);
}

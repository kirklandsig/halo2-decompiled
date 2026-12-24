// @flags /O2 /GL- /GX
// A triangle can move against a set of spheres. Havok runs the test with the spheres first
// and converts each hit back to the triangle's point of view.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

void __cdecl havok_multisphere_triangle_closest_points(void const *a, void const *b, void const *input, void *collector);

// For each sphere within tolerance, the collector moves the contact from the triangle to the
// sphere along the normal by the signed separation, then reverses the normal.
// @retail 0x2f8740
void __cdecl havok_triangle_multisphere_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_multisphere_triangle_closest_points(b, a, input, &flipped);
}

// Sweeping the spheres in the opposite direction keeps the triangle fixed during the test.
// The main collector adds the triangle's displacement times the hit fraction to the hit position.
// The optional collector takes only the closest start hit below tolerance and scales by signed separation.
// @retail 0x2f87a0
void __cdecl havok_triangle_multisphere_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_pair_linear_cast(b, a, &swapped, &first, &second);
	}
	else
	{
		havok_pair_linear_cast(b, a, &swapped, &first, 0);
	}
}

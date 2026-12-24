// @flags /O2 /GL- /GX
// Havok (third-party physics library): queries between the two sides of a
// pair passed on to the function that runs them, with the sides changed.
#include "havok_multisphere_triangle.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_multisphere_triangle_penetrations(void const *a, void const *b, void const *input, void *collector);

// the query with the two sides the other way round, its pairs passed on swapped back
// @retail 0x2f8620
void c_havok_triangle_multisphere_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_multisphere_triangle_test_overlap(b, a, input, &swapped);
}

// the query with the two sides the other way round, its pairs passed on swapped back
// @retail 0x2f8680
void __cdecl havok_triangle_multisphere_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_multisphere_triangle_penetrations(b, a, input, &swapped);
}

// the query with the two sides the other way round, its hits passed on as seen from the other side
// @retail 0x2f86e0
void c_havok_triangle_multisphere_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_multisphere_triangle_collect_contacts(b, a, input, &flipped);
}

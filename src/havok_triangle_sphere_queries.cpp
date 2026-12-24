// @flags /O2 /GL- /GX
// Havok (third-party physics library): queries between the two sides of a
// pair passed on to the function that runs them, with the sides changed.
#include "pair_agents_2eab70.h"
#include "side_swap_collectors_2eb1d0.h"
#include "swapped_query_2ed2a0.h"
#include "triangle_terms_2f0e70.h"

void __cdecl havok_sphere_triangle_penetrations(void const *a, void const *b, void const *input, void *collector);

// the query with the two sides the other way round, its pairs passed on swapped back
// @retail 0x2f17d0
void c_havok_triangle_sphere_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	swapped_collector_2eb1d0 swapped(collector);
	c_havok_sphere_triangle_agent::get_penetrations(b, a, input, &swapped);
}

// the query with the two sides the other way round, its pairs passed on swapped back
// @retail 0x2f1830
void __cdecl havok_triangle_sphere_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	swapped_collector_2eb1d0 swapped(collector);
	havok_sphere_triangle_penetrations(b, a, input, &swapped);
}

// the query with the two sides the other way round, its hits passed on as seen from the other side
// @retail 0x2f1890
void c_havok_triangle_sphere_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	flipped_collector_2ed110 flipped(collector);
	c_havok_sphere_triangle_agent::get_closest_points(b, a, input, &flipped);
}

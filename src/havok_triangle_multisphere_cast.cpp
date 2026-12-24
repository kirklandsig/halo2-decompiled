// @flags /O2 /GL- /GX
// Havok (third-party physics library): queries between the two sides of a
// pair passed on to the function that runs them, with the sides changed.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

void __cdecl havok_multisphere_triangle_closest_points(void const *a, void const *b, void const *input, void *collector);

// the query with the two sides the other way round, its hits passed on as seen from the other side
// @retail 0x2f8740
void __cdecl havok_triangle_multisphere_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_multisphere_triangle_closest_points(b, a, input, &flipped);
}

// the query with the two sides the other way round: its direction turned
// around, and each collector wrapped in one that turns its results back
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

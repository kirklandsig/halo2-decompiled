// @flags /O2 /GL- /GX
// Havok (third-party physics library): queries between the two sides of a
// pair passed on to the function that runs them, with the sides changed.
#include "bounded_pair_queries.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

void __cdecl havok_tree_query_penetrations(void const *a, void const *b, void const *input, void *collector);

// the query with the two sides the other way round, its pairs passed on swapped back
// @retail 0x2eb170
void c_havok_reversed_bounded_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_tree_agent_penetrations(b, a, input, &swapped);
}

// the query with the two sides the other way round, its pairs passed on swapped back
// @retail 0x2eb1d0
void __cdecl havok_tree_query_penetrations_swapped(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_tree_query_penetrations(b, a, input, &swapped);
}

// the query with the two sides the other way round, its hits passed on as seen from the other side
// @retail 0x2eb230
void c_havok_reversed_bounded_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_tree_agent_closest_points(b, a, input, &flipped);
}

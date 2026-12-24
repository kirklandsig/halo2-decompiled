// @flags /O2 /GL- /GX
// Havok (third-party physics library): the implicit destructor of a reference-counted
// object holding an array of pointers, which frees the array's storage
// unless the top bit of its capacity says it does not own it.
#include "havok_multiray_agents.h"
#include "havok_referenced_objects.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

// Casts the pair with its two sides swapped and turns the direction and the results around.
// @retail 0x2f9380 destructor c_havok_multiray_convex_agent
// @retail 0x2f9500 deleting c_havok_multiray_convex_agent
// @retail 0x2f9620 deleting c_havok_convex_multiray_agent
// @retail 0x2f9650 destructor c_havok_convex_multiray_agent

// the query with the two sides the other way round: its direction turned
// around, and each collector wrapped in one that turns its results back
// @retail 0x2f9530
void c_havok_pair_cast_agent::havok_convex_multiray_agent_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_pair_agent_linear_cast(b, a, &swapped, &first, &second);
	}
	else
	{
		havok_pair_agent_linear_cast(b, a, &swapped, &first, 0);
	}
}

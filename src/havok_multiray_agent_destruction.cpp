// @flags /O2 /GL- /GX
// Both shape orders use the same storage for ray contacts. The convex-first agent also reverses casts.
#include "havok_multiray_agents.h"
#include "havok_referenced_objects.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

// @retail 0x2f9380 destructor c_havok_multiray_convex_agent
// @retail 0x2f9500 deleting c_havok_multiray_convex_agent
// @retail 0x2f9620 deleting c_havok_convex_multiray_agent
// @retail 0x2f9650 destructor c_havok_convex_multiray_agent

// The multiray agent expects the rays first. Reversing the direction preserves relative motion,
// and the collectors return hits in the original body order.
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

// @flags /O2 /GL- /GX
// A multiray shape holds a set of line segments. One agent takes the rays first.
// The other takes the convex shape first and reverses the cast below.
// The compiler generates both agent destructors. The contact array destructor
// in havok_multiray_agents.h releases any storage the array owns.
#include "havok_multiray_agents.h"
#include "havok_referenced_objects.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

// @retail 0x2f9380 destructor c_havok_multiray_convex_agent
// @retail 0x2f9500 deleting c_havok_multiray_convex_agent
// @retail 0x2f9620 deleting c_havok_convex_multiray_agent
// @retail 0x2f9650 destructor c_havok_convex_multiray_agent

// Sweeps the convex body against the rays by moving the rays in the opposite direction.
// The multiray agent expects the rays first. Reversing the direction preserves relative motion,
// and the collectors return hits in the original body order.
// @retail 0x2f9530
void c_havok_pair_cast_agent::havok_convex_multiray_agent_cast(void const *convex_body, void const *multiray_body, void const *input, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query reversed_query;
	havok_pair_reverse_cast_query(&reversed_query, query);
	c_havok_flip_cast_collector reversed_collector(query->displacement, collector);
	if (start_collector)
	{
		c_havok_flip_cast_collector reversed_start_collector(query->displacement, start_collector);
		havok_pair_agent_linear_cast(multiray_body, convex_body, &reversed_query, &reversed_collector, &reversed_start_collector);
	}
	else
	{
		havok_pair_agent_linear_cast(multiray_body, convex_body, &reversed_query, &reversed_collector, 0);
	}
}

// @flags /O2 /GL- /GX
// A multiray shape holds a set of line segments. One agent takes the rays first.
// The other takes the convex shape first and reverses the cast below.
// The compiler generates both agent destructors. The contact array destructor
// in physlib_multiray_agents.h releases any storage the array owns.
#include "physlib_multiray_agents.h"
#include "physlib_referenced_objects.h"
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"

// @retail 0x2f9380 destructor c_physlib_multiray_convex_agent
// @retail 0x2f9500 deleting c_physlib_multiray_convex_agent
// @retail 0x2f9620 deleting c_physlib_convex_multiray_agent
// @retail 0x2f9650 destructor c_physlib_convex_multiray_agent

// Passes the rays first to the pair cast and reverses the path.
// The cast calls this agent's virtual closest point query, which swaps the bodies again.
// The collectors return hits in the original body order.
// @retail 0x2f9530
void c_physlib_pair_cast_agent::physlib_convex_multiray_agent_cast(void const *convex_body, void const *multiray_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query reversed_query;
	physlib_pair_reverse_cast_query(&reversed_query, query);
	c_physlib_flip_cast_collector reversed_collector(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector reversed_start_collector(query->displacement, start_collector);
		physlib_pair_agent_linear_cast(multiray_body, convex_body, &reversed_query, &reversed_collector, &reversed_start_collector);
	}
	else
	{
		physlib_pair_agent_linear_cast(multiray_body, convex_body, &reversed_query, &reversed_collector, 0);
	}
}

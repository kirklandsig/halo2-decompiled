// @flags /O2 /GL-
// The collision dispatcher selects a creation function for each ordered pair of shape types.
// This test identifies pairs that use the general convex agent.

#include "physlib_dispatcher_convex_test.h"
#include "physlib_convex_pair_queries.h"

// @retail 0x2f98a0
s_physlib_pair_test_result __cdecl physlib_dispatcher_uses_convex_agent(s_physlib_pair_create_table const *dispatcher, long first_type, long second_type)
{
	if (dispatcher->functions[first_type][second_type] == physlib_convex_agent_create)
	{
		return true;
	}
	return false;
}

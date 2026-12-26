// @flags /O2 /GL-
// The collision dispatcher selects a creation function for each ordered pair of shape types.
// This test identifies pairs that use the general convex agent.

#include "havok_dispatcher_convex_test.h"
#include "havok_convex_pair_queries.h"

enum
{
	k_havok_shape_type_count = 32
};

struct s_havok_pair_test_result
{
	char value;

	s_havok_pair_test_result(bool result) : value((char)result)
	{
	}
};

typedef void *(__cdecl *t_havok_pair_create_callback)(long first_side, long second_side, long collision_input, long contact_manager);

struct s_havok_pair_create_table
{
	char unknown0[0x18c];
	t_havok_pair_create_callback functions[k_havok_shape_type_count][k_havok_shape_type_count];
};

// @retail 0x2f98a0
s_havok_pair_test_result __cdecl havok_dispatcher_uses_convex_agent(s_havok_pair_create_table const *dispatcher, long first_type, long second_type)
{
	if (dispatcher->functions[first_type][second_type] == havok_convex_agent_create)
	{
		return true;
	}
	return false;
}

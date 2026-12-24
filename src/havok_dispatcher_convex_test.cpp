// @flags /O2 /GL-
// The collision dispatcher selects a creation function for each ordered pair of shape types.
// This test identifies pairs that use the general convex agent.

struct s_havok_pair_test_result
{
	char value;

	s_havok_pair_test_result(bool value_) : value((char)value_) {}
};

typedef void *(__cdecl *t_havok_pair_create_callback)(long first_side, long second_side, long collision_input, long value);

void *__cdecl havok_convex_agent_create(long first_side, long second_side, long collision_input, long value);

struct s_havok_pair_create_table
{
	char unknown0[0x18c];
	t_havok_pair_create_callback functions[32][32];
};

// @retail 0x2f98a0
s_havok_pair_test_result __cdecl havok_dispatcher_uses_convex_agent(s_havok_pair_create_table const *dispatcher, long first, long second)
{
	if (dispatcher->functions[first][second] == havok_convex_agent_create)
	{
		return true;
	}
	return false;
}

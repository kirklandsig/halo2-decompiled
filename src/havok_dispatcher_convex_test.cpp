// @flags /O2 /GL-
// Havok (third-party physics library): whether a dispatcher's table holds
// one particular creation function for a pair of kinds.

struct s_havok_pair_test_result
{
	char value;

	s_havok_pair_test_result(bool value_) : value((char)value_) {}
};

typedef void *(__cdecl *t_havok_pair_create_callback)(long arg_0, long arg_1, long arg_2, long value);

void *__cdecl havok_convex_agent_create(long arg_0, long arg_1, long arg_2, long value);

struct s_havok_pair_create_table
{
	char unknown0[0x18c];
	t_havok_pair_create_callback functions[32][32];
};

// Checks whether the dispatcher creates the general convex agent for two shape kinds.
// @retail 0x2f98a0
s_havok_pair_test_result __cdecl havok_dispatcher_uses_convex_agent(s_havok_pair_create_table const *dispatcher, long first, long second)
{
	if (dispatcher->functions[first][second] == havok_convex_agent_create)
	{
		return true;
	}
	return false;
}

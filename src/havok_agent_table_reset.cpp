// @flags /O2 /GL-
// Havok (third-party physics library): the collision dispatcher's tables of handlers for pairs of shape
// types set back to their defaults, and the switch for its check on the order of registration.

#include "havok_dispatcher_views.h"

enum
{
	k_havok_shape_type_count = 32,
	k_havok_default_pair_weight = 100
};

static void __cdecl default_handler_a(void)
{
}

static void __cdecl default_handler_b(void)
{
}

static void __cdecl default_handler_c(void)
{
}

// Each pair gets the default agent creation function and three handlers that do nothing.
// A weight of 100 lets the first registration replace these defaults without an override warning.
// @retail 0x2e5990
void s_havok_agent_reset_view::reset()
{
	for (int i = 0; i < k_havok_shape_type_count; i++)
	{
		for (int j = 0; j < k_havok_shape_type_count; j++)
		{
			entry[i][j] = default_entry;
			first[i][j] = default_handler_a;
			second[i][j] = default_handler_b;
			third[i][j] = default_handler_c;
			cell[i][j].weight = k_havok_default_pair_weight;
		}
	}
}

#include "havok_agent_table.h"

// Turns on or off the check that a new agent does not replace a more specialized one.
// The flag is passed in a class of its own to match the original's code.
// @retail 0x2e5a10
void s_havok_collision_dispatcher::havok_agent_table_check_overrides(s_havok_agent_override_check override_check)
{
	checks_overrides = override_check.checks_overrides;
}

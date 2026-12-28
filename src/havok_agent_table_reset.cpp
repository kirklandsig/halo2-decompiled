// @flags /O2 /GL-
// Havok (third-party physics library): the collision dispatcher's tables of handlers for pairs of shape
// types set back to their defaults, and the switch for its check on the order of registration.

#include "havok_dispatcher_views.h"

enum
{
	k_havok_default_pair_level = 100
};

static void __cdecl default_penetration_handler(void)
{
}

static void __cdecl default_closest_points_handler(void)
{
}

static void __cdecl default_linear_cast_handler(void)
{
}

// Resets every pair of shape types to the default agent creation function, three handlers that do nothing,
// and level 100. Starting at level 100 lets the first registration replace these defaults without an override warning.
// @retail 0x2e5990
void s_havok_agent_reset_view::reset()
{
	for (int i = 0; i < k_dispatch_shape_count; i++)
	{
		for (int j = 0; j < k_dispatch_shape_count; j++)
		{
			create[i][j] = default_agent_factory;
			penetration[i][j] = default_penetration_handler;
			closest[i][j] = default_closest_points_handler;
			linear_cast[i][j] = default_linear_cast_handler;
			pair_records[i][j].level = k_havok_default_pair_level;
		}
	}
}

#include "havok_agent_table.h"

// Controls the warning when a less specialized agent replaces a more specialized one. Replacement proceeds either
// way. The flag is passed in a class of its own to match the original's code.
// @retail 0x2e5a10
void s_havok_collision_dispatcher::havok_agent_table_check_overrides(s_havok_agent_override_check override_check)
{
	checks_overrides = override_check.checks_overrides;
}

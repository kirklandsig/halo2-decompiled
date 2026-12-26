// @flags /O2 /GL-
// Havok (third-party physics library): the collision dispatcher's tables of handlers for pairs of shape
// types set back to their defaults, and the switch for its check on the order of registration.

#include "havok_dispatcher_views.h"

enum
{
	k_havok_shape_type_count = 32,
	k_havok_default_pair_weight = 100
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

// Each pair gets the default agent creation function and three handlers that do nothing.
// The weight is the registration level used by havok_agent_table_install_pair.
// Starting at 100 lets the first registration replace these defaults without an override warning.
// @retail 0x2e5990
void s_havok_agent_reset_view::reset()
{
	for (int i = 0; i < k_havok_shape_type_count; i++)
	{
		for (int j = 0; j < k_havok_shape_type_count; j++)
		{
			entry[i][j] = default_entry;
			first[i][j] = default_penetration_handler;
			second[i][j] = default_closest_points_handler;
			third[i][j] = default_linear_cast_handler;
			cell[i][j].weight = k_havok_default_pair_weight;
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

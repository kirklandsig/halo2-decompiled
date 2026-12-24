// @flags /O2 /GL-
// Havok (third-party physics library): the constructor of the object that
// dispatches pair queries by the two shapes' types: an empty object in every
// slot of its 8x8 table of shared objects, a mask for each of 32 types, two
// empty arrays, and its 32x32 tables of handlers reset to their defaults
// (0x2e5990).
#include "dispatcher_views_2e5990.h"

// Selects collision routines by shape pair and tracks response objects, fallback types and registrations.
// @retail 0x2e5fd0
s_havok_collision_dispatcher::s_havok_collision_dispatcher(void *default_entry_, c_havok_referenced_object *empty)
	: c_havok_dispatcher_base(default_entry_)
{
	has_installed_agents = false;
	checks_overrides = true;
	for (int i = 0; i < 8; i++)
	{
		for (int j = 0; j < 8; j++)
		{
			shared[i][j] = empty;
			if (empty)
			{
				empty->reference_count++;
			}
		}
	}
	for (int type = 0; type < 32; type++)
	{
		type_mask[type] = 1 << type;
	}
	((s_havok_agent_reset_view *)this)->reset();
}

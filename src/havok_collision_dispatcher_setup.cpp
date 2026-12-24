// @flags /O2 /GL-
// Havok (third-party physics library): creating the collision dispatcher, which picks the routines for a pair
// of shapes by their two types.
#include "havok_dispatcher_views.h"

// default_entry_ is the function that creates the agent of a pair for which nothing is registered. empty is
// the contact factory of every pair of response types until another is set, and gets a reference for each of
// the 64 pairs. Each shape type is handled only as itself at first.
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

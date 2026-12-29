// @flags /O2 /GL-
// Startup constructs one empty agent in static storage. Shape pairs excluded by a collision
// filter share this agent.

#include "empty_pair_agent.h"
#include "layout_checks.h"
#include "physlib_empty_agent_singleton.h"

CHECK_LAYOUT(sizeof(s_physlib_empty_agent_storage) == 0xc &&
	offsetof(c_physlib_empty_pair_agent, contact_manager) == 8);
s_physlib_empty_agent_storage g_physlib_empty_pair_agent;

// @retail 0x301a40
s_physlib_empty_agent_storage *__cdecl physlib_get_empty_pair_agent()
{
	return &g_physlib_empty_pair_agent;
}

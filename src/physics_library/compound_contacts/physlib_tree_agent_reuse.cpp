// @flags /O2 /GL-

#include "physlib_tree_agent.h"
#include "physlib_tree_agent_reuse.h"

// Controls whether tree agents can reuse an overlap search when both corners of the bounds stay within
// half the query tolerance of their cached positions on each axis. Reuse starts enabled.
// physlib_world_step, scenery_unregister and attempts to break surfaces disable it. No caller enables it again.
// The children can change while the bounds stay put. A fresh search still keeps agents for surviving keys.
// @retail 0x2e90a0
void __cdecl physlib_set_tree_agent_reuse(s_physlib_tree_reuse_flag reuse)
{
	g_physlib_tree_agent_reuse_enabled = reuse.enabled;
}

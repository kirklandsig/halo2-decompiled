// @flags /O2 /GL-

#include "havok_tree_agent.h"
#include "havok_tree_agent_reuse.h"

// Tree agents can skip the overlap search when both corners of the bounds stay within
// half the query tolerance of their cached positions on each axis. Breaking a surface
// disables this shortcut because the children can change while the bounds stay put.
// A fresh search still keeps agents for surviving keys.
// @retail 0x2e90a0
void __cdecl havok_set_tree_agent_reuse(s_havok_tree_reuse_flag reuse)
{
	g_havok_tree_agent_reuse_enabled = reuse.enabled;
}

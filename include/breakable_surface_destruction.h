// Physics tree agents can skip the search for overlapping children while the search bounds barely move.
// Breaking a surface disables this shortcut so the agents check the changed tree again.
#ifndef BREAKABLE_SURFACE_DESTRUCTION_H
#define BREAKABLE_SURFACE_DESTRUCTION_H

// a bool in a type of its own, to match the original's code
struct s_havok_tree_reuse_flag
{
	s_havok_tree_reuse_flag(bool value) : enabled(value) {}
	s_havok_tree_reuse_flag(s_havok_tree_reuse_flag const &other) : enabled(other.enabled) {}

	bool enabled;
};

void __cdecl havok_set_tree_agent_reuse(s_havok_tree_reuse_flag reuse);

#endif

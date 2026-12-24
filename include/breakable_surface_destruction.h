#ifndef BREAKABLE_SURFACE_DESTRUCTION_H
#define BREAKABLE_SURFACE_DESTRUCTION_H

struct s_havok_tree_reuse_flag
{
	s_havok_tree_reuse_flag(bool value) : enabled(value) {}
	s_havok_tree_reuse_flag(s_havok_tree_reuse_flag const &other) : enabled(other.enabled) {}

	bool enabled;
};

void __cdecl havok_set_tree_agent_reuse(s_havok_tree_reuse_flag arg_0);

#endif

// The switch that lets the tree agents of the physics library keep their child agents while the shapes have
// barely moved. It is turned off when a surface breaks, since the agents must then look for the children
// again.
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

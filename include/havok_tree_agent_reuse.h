/* Tree agents can reuse a list of overlapping children. Breaking a surface disables reuse so the next
   search sees the changed tree. */

#ifndef HAVOK_TREE_AGENT_REUSE_H
#define HAVOK_TREE_AGENT_REUSE_H

/* The world step and surface destruction pass this switch to the tree agents.
   The bool has a type of its own to match the original's code. */
struct s_havok_tree_reuse_flag
{
	s_havok_tree_reuse_flag(bool value) : enabled(value) {}
	s_havok_tree_reuse_flag(s_havok_tree_reuse_flag const &other) : enabled(other.enabled) {}

	bool enabled;
};

/* Enables or disables reuse for all trees. Both corners must stay within half the tolerance on each axis. */
void __cdecl havok_set_tree_agent_reuse(s_havok_tree_reuse_flag reuse);

#endif

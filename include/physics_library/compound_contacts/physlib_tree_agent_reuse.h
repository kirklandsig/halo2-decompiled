/* Tree agents can reuse a list of overlapping children. An attempt to shatter a surface disables reuse
   even if the surface stays intact. */

#ifndef PHYSLIB_TREE_AGENT_REUSE_H
#define PHYSLIB_TREE_AGENT_REUSE_H

/* The world step, surface destruction and scenery removal all pass false to disable reuse.
   The bool has a type of its own to match the original's code. */
struct s_physlib_tree_reuse_flag
{
	s_physlib_tree_reuse_flag(bool value) : enabled(value) {}
	s_physlib_tree_reuse_flag(s_physlib_tree_reuse_flag const &other) : enabled(other.enabled) {}

	bool enabled;
};

/* Enables or disables reuse for all trees. An overlap search can be skipped when both box corners move
   at most half the query tolerance on each axis from their cached positions. A cast always searches. */
void __cdecl physlib_set_tree_agent_reuse(s_physlib_tree_reuse_flag reuse);

#endif

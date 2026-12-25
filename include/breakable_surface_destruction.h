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

struct s_damage_event;

/* For positive resistance, the usual break chance is scaled damage times the armor multiplier divided by
   resistance. */
void __fastcall breakable_surface_try_shatter(
	long index, long bit, s_damage_event *input_data, long surface_index);

#endif

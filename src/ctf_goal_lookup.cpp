/* Finds the team that a goal marker belongs to, for the message that a bomb was planted. */
#include "ctf_assault_engine.h"
#include "globals.h"
#include "ctf_goal_lookup.h"

enum
{
	k_team_designator_count = 9
};

/* the base (0 to 8) that has the marker as its first or second goal, or 9 if there is none */
static __forceinline long find_goal_base(long marker_index)
{
	long slot;

	for (slot = 0; slot < k_team_designator_count; slot++)
	{
		if (g_ctf_objective_table->first_goal_markers[slot] == marker_index ||
			g_ctf_objective_table->second_goal_markers[slot] == marker_index)
			break;
	}

	return slot;
}

/* the team that a base was given to, or -1 */
static inline long team_for_base(long slot)
{
	if (slot < k_team_designator_count)
		return (short)g_multiplayer_match_state->base_teams.team_indices[slot];
	return NONE;
}

// Returns the team of the first base with this marker in either goal slot, or NONE if there is no match or no team.
// Passing NONE matches the first base with a missing goal.
// @retail 0x242b60
long ctf_goal_get_team(long marker_index)
{
	return team_for_base(find_goal_base(marker_index));
}

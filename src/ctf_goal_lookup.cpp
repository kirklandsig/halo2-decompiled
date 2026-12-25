/* Finds the team that a goal marker belongs to, for the message that a bomb was planted. */
#include "game_engine_markers.h"
#include "globals.h"
#include "ctf_goal_lookup.h"

/* the base (0 to 8) that has the marker as its first or second goal, or 9 if there is none */
static __forceinline long slot_find(long value)
{
	long i;

	for (i = 0; i < 9; i++)
	{
		if (g_ctf_objective_table->b[i] == value || g_ctf_objective_table->c[i] == value)
			break;
	}

	return i;
}

/* the team that a base was given to, or -1 */
static inline long slot_name(long slot)
{
	if (slot < 9)
		return (short)g_multiplayer_match_state->name.c[slot];
	return NONE;
}

// Returns the team whose goal the marker is, or -1.
// @retail 0x242b60
long ctf_goal_get_team(long value)
{
	return slot_name(slot_find(value));
}

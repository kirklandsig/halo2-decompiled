#include "base_definitions.h"
#include "globals.h"

// @flags /O2 /Ob1 /Gr

/* The team helpers of the multiplayer globals (g_multiplayer_match_state): the mask of the
   active teams at +0xc and the team table at +0xc18 (a count, then entries of
   16 bytes). Decompiled by lane O because the engine at 0x459d18
   (ctf_assault.cpp) calls them with register arguments. Retail never
   inlines them, hence /Ob1. */

struct s_team_entry
{
	long l0;
	short team;
	byte unknown06[0x10 - 0x06];
};

struct s_team_globals
{
	byte unknown00[0xc];
	word field_c_2;
	byte unknown0e[0xc14 - 0xe];
	long engine_index;
	long team_count;
	s_team_entry teams[1];
};

/* a copy of game_engine_is_team_game (game_engine_state_queries.cpp), which retail inlines here */
static inline bool game_has_teams()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game_options->flags184.bit0;

	return result;
}

// Finds the first objective record for the given team or returns null if there is none.
// @retail 0x15e410
s_team_entry *game_engine_find_team_entry(short team)
{
	s_team_globals *g = (s_team_globals *)g_multiplayer_match_state;
	s_team_entry *result = 0;

	if (g_game_engine_table[g->engine_index])
	{
		for (long i = 0; i < g->team_count; i++)
		{
			if (g->teams[i].team == team)
			{
				result = &g->teams[i];
				break;
			}
		}
	}

	return result;
}

// Checks whether team play is enabled and at least one player is currently on the team.
// @retail 0x161e10
bool game_engine_team_has_players(long team)
{
	bool result = false;

	if (game_has_teams() && team >= 0 && team < 8)
		result = (((s_team_globals *)g_multiplayer_match_state)->field_c_2 & (1 << team)) != 0;

	return result;
}

// Finds the next team with players, wrapping around and returning -1 if there is no other team.
// @retail 0x161eb0
long game_engine_next_playing_team(long team)
{
	long result = NONE;

	for (long i = 0; i < 7; i++)
	{
		team++;
		if (team == 8)
			team = 0;
		if (((s_team_globals *)g_multiplayer_match_state)->field_c_2 & (1 << team))
		{
			result = team;
			break;
		}
	}

	return result;
}

// @flags /O2 /Ob1 /Gr
/* Questions about the teams of the multiplayer match (g_multiplayer_match_state): the objective item of a
   team, whether a team has players, and which team with players comes next. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_team_lookup.h"

/* An objective item that the engine keeps track of, a flag or bomb for example. l0 is its object index. */
struct s_team_entry
{
	long l0;
	short team;
	byte unknown06[0x10 - 0x06];
};

/* The part of the match state that these functions read. playing_teams has a bit for each team with a player
   who has not left. */
struct s_team_globals
{
	byte unknown00[0xc];
	word playing_teams;
	byte unknown0e[0xc14 - 0xe];
	long engine_index;
	long team_count;
	s_team_entry teams[1];
};

/* A copy of game_engine_is_team_game (game_engine_state_queries.cpp), to match the original's code. */
static inline bool game_has_teams()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game_options->variant_flags.bit0;

	return result;
}

// Finds the first objective item of a team, or returns null if it has none. Team 8 is the neutral one.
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

// Tells whether a team has a player who has not left. False in a game without teams.
// @retail 0x161e10
bool game_engine_team_has_players(long team)
{
	bool result = false;

	if (game_has_teams() && team >= 0 && team < 8)
		result = (((s_team_globals *)g_multiplayer_match_state)->playing_teams & (1 << team)) != 0;

	return result;
}

// Finds the next team with players after this one, going on with team 0 after team 7, or returns NONE. With
// NONE as the team, the search starts at team 0 and leaves out team 7.
// @retail 0x161eb0
long game_engine_next_playing_team(long team)
{
	long result = NONE;

	for (long i = 0; i < 7; i++)
	{
		team++;
		if (team == 8)
			team = 0;
		if (((s_team_globals *)g_multiplayer_match_state)->playing_teams & (1 << team))
		{
			result = team;
			break;
		}
	}

	return result;
}

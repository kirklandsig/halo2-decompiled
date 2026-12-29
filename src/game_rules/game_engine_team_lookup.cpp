// @flags /O2 /Ob1 /Gr
/* Looks up objective items by slot and finds teams that still have players in the match. */

#include "game_engine_shared_rules.h"
#include "game_engine_team_lookup.h"

/* Returns true if a multiplayer engine is present and the game has teams.
   This is a copy of game_engine_is_team_game (game_engine_state_queries.cpp) to match the original's code. */
static inline bool game_has_teams()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game->variant_flags.teams_enabled;

	return result;
}

// Finds the first item in this slot. The slot identifies a ball in Oddball, a territory in Territories,
// or a team in Capture the Flag and Assault, where slot 8 holds the neutral objective.
// @retail 0x15e410
s_game_engine_object_entry *game_engine_find_objective_entry(short objective_slot)
{
	s_game_engine_globals *match = game_engine_multiplayer_state();
	s_game_engine_object_entry *result = 0;

	if (g_game_engine_table[match->engine_index])
	{
		for (long i = 0; i < match->objective_count; i++)
		{
			if (match->objectives[i].objective_slot == objective_slot)
			{
				result = &match->objectives[i];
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

	if (game_has_teams() && team >= 0 && team < k_variant_team_limit)
		result = (game_engine_multiplayer_state()->playing_teams & (1 << team)) != 0;

	return result;
}

// Searches the next seven teams for one with players, wrapping from team 7 to team 0.
// Returns NONE if no other team has players. With NONE as the starting team, searches teams 0 through 6.
// @retail 0x161eb0
long game_engine_next_playing_team(long team)
{
	long result = NONE;

	for (long i = 0; i < k_variant_team_limit - 1; i++)
	{
		team++;
		if (team == k_variant_team_limit)
			team = 0;
		if (game_engine_multiplayer_state()->playing_teams & (1 << team))
		{
			result = team;
			break;
		}
	}

	return result;
}

// @flags /O2 /Gr
/* What the statistics screen reads from the results of a finished multiplayer game
   (postgame_statistics.cpp). The queries answer only once the results are valid and final. The two
   functions that store the score and standing of a player or team work only before that, while the game is
   recorded. */

#include "base_definitions.h"
#include "globals.h"
#include "game_results_snapshot.h"
#include "game_results_queries.h"

/* Gets a player's count for one category of damage, or -1. statistic is 0 kills, 1 deaths, 2 betrayals,
   3 suicides, 4 shots fired, 5 shots that hit or 6 headshots. The record has 45 category slots.
   game_results_category_from_damage_type returns indices 0 through 40. */
// @retail 0x001969d0
long game_results_get_player_category_statistic(long player, long statistic, long category)
{
	long lookup_hit_value = -1;
	if (g_game_results.valid && g_game_results.final)
	{
		lookup_hit_value = (&g_game_results.counters.groups[0][0x4e])[player * 0x1b5 + statistic + category * 8].value;
	}
	return lookup_hit_value;
}

/* how many of one medal (0 to 31) a player earned, or -1 */
// @retail 0x00196a10
long game_results_get_player_medal_count(long player, long medal)
{
	long medal_count = -1;
	if (g_game_results.valid && g_game_results.final)
	{
		medal_count = (&g_game_results.counters.groups[0][0x2d])[player * 0x1b5 + medal].value;
	}
	return medal_count;
}

/* how often a player killed another one (statistic 0) or was killed by that one (statistic 1), or -1 */
// @retail 0x00196a50
long game_results_get_player_versus_statistic(long player, long opponent, long statistic)
{
	long value = -1;
	if (g_game_results.valid && g_game_results.final)
	{
		value = (&g_game_results.counters.pairs[0][0][0])[(player * 16 + opponent) * 2 + statistic].value;
	}
	return value;
}

/* the game type (s_game_results), which decides the statistics that are shown, or 0 */
// @retail 0x00196a90
long game_results_get_game_type()
{
	long game_type = 0;
	if (g_game_results.valid && g_game_results.final)
	{
		game_type = g_game_results.game_type;
	}
	return game_type;
}

/* Stores a player's score and standing, 0 for first place. The score is cut to 16 bits, not clamped as that
   of a team is. */
// @retail 0x00196ab0
void game_results_set_player_score(long player, long score, short standing)
{
	if (g_game_results.enabled && !g_game_results.final && player != NONE && game_results_get_player_view(player)->active)
	{
		game_results_get_player_view(player)->score = score;
		game_results_get_player_view(player)->standing = standing;
	}
}

/* stores a team's score, clamped to 16 bits, and its standing, 0 for first place */
// @retail 0x00196b00
void game_results_set_team_score(long team, long score, char standing)
{
	if (g_game_results.enabled && !g_game_results.final && team >= 0 && team < 8 && g_game_results.teams[team].active)
	{
		if (score < -0x8000)
		{
			score = -0x8000;
		}
		else if (score > 0x7fff)
		{
			score = 0x7fff;
		}
		g_game_results.teams[team].value = (word)score;
		g_game_results.teams[team].standing = standing;
	}
}

// @retail 0x00196b70
long game_results_get_player_score(long player)
{
	long score = 0;
	if (g_game_results.valid && g_game_results.final && player != NONE && game_results_get_player_view(player)->active)
	{
		score = game_results_get_player_view(player)->score;
	}
	return score;
}

// @retail 0x00196bb0
long game_results_get_team_score(long team)
{
	long score = 0;
	if (g_game_results.valid && g_game_results.final && team >= 0 && team < 8 && g_game_results.teams[team].active)
	{
		score = (short)g_game_results.teams[team].value;
	}
	return score;
}

/* Returns the player's standing or -1 if unavailable. In team games this reads the team's standing
   from any of the 16 slots, although game_results_get_team_standing accepts only teams 0 through 7. */
// @retail 0x00196bf0
long game_results_get_player_standing(long player)
{
	long standing = -1;
	if (g_game_results.valid && g_game_results.final && player != NONE && game_results_get_player_view(player)->active)
	{
		if (g_game_results.variant_flags & 1)
		{
			long team = game_results_get_player_view(player)->team_index;
			if (team == NONE)
			{
				return NONE;
			}
			if (team >= 0 && team < 16 && g_game_results.teams[team].active)
			{
				standing = (char)g_game_results.teams[team].standing;
			}
		}
		else
		{
			standing = game_results_get_player_view(player)->standing;
		}
	}
	return standing;
}

/* a team's standing; without an answer this is 0, the same as first place */
// @retail 0x00196c60
long game_results_get_team_standing(long team)
{
	long standing = 0;
	if (g_game_results.valid && g_game_results.final && team >= 0 && team < 8 && g_game_results.teams[team].active)
	{
		standing = (char)g_game_results.teams[team].standing;
	}
	return standing;
}

/* a player's name as a wide string, empty when there is none */
// @retail 0x00196ca0
void *game_results_get_player_name(long player)
{
	void *name = (void *)L"";
	if (g_game_results.valid && g_game_results.final && player != NONE && game_results_get_player_view(player)->active)
	{
		name = game_results_get_player_view(player)->data;
	}
	return name;
}

/* a player's identifier (an s_id_triplet), or null */
// @retail 0x00196ce0
void *game_results_get_player_identifier(long player)
{
	void *identifier = 0;
	if (g_game_results.valid && g_game_results.final && player != NONE && game_results_get_player_view(player)->active)
	{
		identifier = game_results_get_player_view(player)->participant_identity;
	}
	return identifier;
}

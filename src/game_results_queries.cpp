// @flags /O2 /Gr
/* What the statistics screen reads from the results of a finished multiplayer game
   (postgame_statistics.cpp). The queries answer only once the results are valid and final. The two
   functions that store the score and standing of a player or team work only before that, while the game is
   recorded. Player and opponent numbers select result slots from 0 through 15.
   The first three queries trust the caller to supply valid indices. The later functions that take a player
   reject only NONE, so the caller must keep the number within the 16 slots. */

#include "base_definitions.h"
#include "globals.h"
#include "game_results_snapshot.h"
#include "game_results_queries.h"
#include "game_variant_validation.h"

/* Returns one of a player's statistics for one category of damage, or -1 until results are valid and final.
   statistic is an e_game_category_statistic. category is 0 through 44, but damage types map only to 0 through 40. */
// @retail 0x001969d0
long game_results_get_player_category_statistic(long player, long statistic, long category)
{
	long lookup_hit_value = NONE;
	if (g_game_results.valid && g_game_results.final)
	{
		lookup_hit_value = (&g_game_results.counters.player_counters[0][s_game_results_snapshot::k_damage_counter_offset])
			[player * (long)k_results_player_stride + statistic
				+ category * (long)s_game_results_snapshot::k_damage_counter_stride].value;
	}
	return lookup_hit_value;
}

/* Returns how many times the player earns the selected medal (0 through 31), or -1
   until the results are valid and final. */
// @retail 0x00196a10
long game_results_get_player_medal_count(long player, long medal)
{
	long medal_count = NONE;
	if (g_game_results.valid && g_game_results.final)
	{
		medal_count = (&g_game_results.counters.player_counters[0][s_game_results_snapshot::k_medal_counter_offset])
			[player * (long)k_results_player_stride + medal].value;
	}
	return medal_count;
}

/* Returns how often the player kills the opponent (_versus_kills) or the opponent kills the player
   (_versus_deaths). These counts include kills for which the killer gets no credit.
   Returns -1 until the results are valid and final. */
// @retail 0x00196a50
long game_results_get_player_versus_statistic(long player, long opponent, long statistic)
{
	long versus_count = NONE;
	if (g_game_results.valid && g_game_results.final)
	{
		versus_count = (&g_game_results.counters.pairs[0][0][0])
			[(player * (long)k_results_slot_count + opponent) * (long)k_results_pair_statistics + statistic].value;
	}
	return versus_count;
}

// Returns the variant's multiplayer engine (e_match_engine), which selects the statistics to show.
// Returns _match_engine_inactive until the results are valid and final.
// @retail 0x00196a90
long game_results_get_game_type()
{
	long game_type = _match_engine_inactive;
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

/* Stores a team's score, clamped to 16 bits, and its standing, 0 for first place. */
// @retail 0x00196b00
void game_results_set_team_score(long team, long score, char standing)
{
	if (g_game_results.enabled && !g_game_results.final && team >= 0 && team < k_variant_team_limit
		&& g_game_results.teams[team].active)
	{
		if (score < k_minimum_result_score)
		{
			score = k_minimum_result_score;
		}
		else if (score > k_maximum_result_score)
		{
			score = k_maximum_result_score;
		}
		g_game_results.teams[team].score = (word)score;
		g_game_results.teams[team].standing = standing;
	}
}

// Returns the final player score, or zero for missing, inactive or unfinished results.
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

// Returns the final team score as a signed value, or zero if unavailable.
// @retail 0x00196bb0
long game_results_get_team_score(long team)
{
	long score = 0;
	if (g_game_results.valid && g_game_results.final && team >= 0 && team < k_variant_team_limit
		&& g_game_results.teams[team].active)
	{
		score = (short)g_game_results.teams[team].score;
	}
	return score;
}

/* Returns the player's standing or -1 if unavailable. In team games this reads the team's standing
   from any of the 16 slots, although game_results_get_team_standing accepts only teams 0 through 7. */
// @retail 0x00196bf0
long game_results_get_player_standing(long player)
{
	long standing = NONE;
	if (g_game_results.valid && g_game_results.final && player != NONE && game_results_get_player_view(player)->active)
	{
		if (g_game_results.variant_flags & k_variant_teams_flag)
		{
			long team = game_results_get_player_view(player)->team_index;
			if (team == NONE)
			{
				return NONE;
			}
			if (team >= 0 && team < k_results_slot_count && g_game_results.teams[team].active)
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

// Returns an active team's final standing, possibly NONE, for team indices 0 through 7.
// Invalid or unfinished results and missing teams give zero, like first place.
// @retail 0x00196c60
long game_results_get_team_standing(long team)
{
	long standing = 0;
	if (g_game_results.valid && g_game_results.final && team >= 0 && team < k_variant_team_limit
		&& g_game_results.teams[team].active)
	{
		standing = (char)g_game_results.teams[team].standing;
	}
	return standing;
}

// Returns the player's name as a wide string, or an empty string when unavailable.
// The name is at the start of the player's configuration.
// @retail 0x00196ca0
void *game_results_get_player_name(long player)
{
	void *name = (void *)L"";
	if (g_game_results.valid && g_game_results.final && player != NONE && game_results_get_player_view(player)->active)
	{
		name = game_results_get_player_view(player)->configuration;
	}
	return name;
}

/* Returns a pointer to the player's identifier (an s_id_triplet) in the final results,
   or null if unavailable. */
// @retail 0x00196ce0
void *game_results_get_player_identifier(long player)
{
	void *identifier = 0;
	if (g_game_results.valid && g_game_results.final && player != NONE && game_results_get_player_view(player)->active)
	{
		identifier = game_results_get_player_view(player)->identity;
	}
	return identifier;
}

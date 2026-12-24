#include "base_definitions.h"
#include "globals.h"
#include "input_record.h"

// @flags /O2 /Gr

/* GAME_RESULTS_QUERIES.CPP: the queries of the game results (the record that the
   "game-results" message carries, game_results_record_and_updates.cpp) that the postgame
   carnage report reads (postgame_statistics.cpp), and the two calls that store a
   player's and a team's score and standing while the game runs. A query
   answers only once the results are both valid (g_game_results_valid) and final
   (g_game_results_final); a store happens only while they are kept (g_game_results_enabled) and not
   yet final. The players' entries are reached through input_device() */

/* the teams' entries: active, standing (unknown01) and score (value) */

/* a player's statistic of one category (the 45 blocks of 8 counters at
   +0x9c of each player's counters) */
// @retail 0x001969d0
long game_results_get_player_category_statistic(long player, long statistic, long category)
{
	long lookup_hit_value = -1;
	if (g_game_results_valid && g_game_results_final)
	{
		lookup_hit_value = g_game_results_category_counters[player * 0x1b5 + statistic + category * 8].value;
	}
	return lookup_hit_value;
}

/* how many of one medal (0..31) a player earned */
// @retail 0x00196a10
long game_results_get_player_medal_count(long player, long medal)
{
	long medal_count = -1;
	if (g_game_results_valid && g_game_results_final)
	{
		medal_count = g_game_results_medal_counters[player * 0x1b5 + medal].value;
	}
	return medal_count;
}

/* one of the two statistics a player holds against another player */
// @retail 0x00196a50
long game_results_get_player_versus_statistic(long player, long opponent, long statistic)
{
	long value = -1;
	if (g_game_results_valid && g_game_results_final)
	{
		value = g_game_results_versus_counters[(player * 16 + opponent) * 2 + statistic].value;
	}
	return value;
}

/* the game type, which picks the statistics the report shows */
// @retail 0x00196a90
long game_results_get_game_type()
{
	long game_type = 0;
	if (g_game_results_valid && g_game_results_final)
	{
		game_type = g_game_results_game_type;
	}
	return game_type;
}

// @retail 0x00196ab0
void game_results_set_player_score(long player, long score, short standing)
{
	if (g_game_results_enabled && !g_game_results_final && player != NONE && input_device(player)->active)
	{
		input_device(player)->axis = score;
		input_device(player)->button = standing;
	}
}

/* stores a team's score, clamped to a short, and standing */
// @retail 0x00196b00
void game_results_set_team_score(long team, long score, char standing)
{
	if (g_game_results_enabled && !g_game_results_final && team >= 0 && team < 8 && g_game_results_teams[team].active)
	{
		if (score < -0x8000)
		{
			score = -0x8000;
		}
		else if (score > 0x7fff)
		{
			score = 0x7fff;
		}
		g_game_results_teams[team].value = (word)score;
		g_game_results_teams[team].standing = standing;
	}
}

// @retail 0x00196b70
long game_results_get_player_score(long player)
{
	long score = 0;
	if (g_game_results_valid && g_game_results_final && player != NONE && input_device(player)->active)
	{
		score = input_device(player)->axis;
	}
	return score;
}

// @retail 0x00196bb0
long game_results_get_team_score(long team)
{
	long score = 0;
	if (g_game_results_valid && g_game_results_final && team >= 0 && team < 8 && g_game_results_teams[team].active)
	{
		score = (short)g_game_results_teams[team].value;
	}
	return score;
}

/* a player's standing; in a team game (g_game_results_variant_flags bit 0) its team's */
// @retail 0x00196bf0
long game_results_get_player_standing(long player)
{
	long standing = -1;
	if (g_game_results_valid && g_game_results_final && player != NONE && input_device(player)->active)
	{
		if (g_game_results_variant_flags & 1)
		{
			long team = input_device(player)->slot;
			if (team == NONE)
			{
				return NONE;
			}
			if (team >= 0 && team < 16 && g_game_results_teams[team].active)
			{
				standing = (char)g_game_results_teams[team].standing;
			}
		}
		else
		{
			standing = input_device(player)->button;
		}
	}
	return standing;
}

// @retail 0x00196c60
long game_results_get_team_standing(long team)
{
	long standing = 0;
	if (g_game_results_valid && g_game_results_final && team >= 0 && team < 8 && g_game_results_teams[team].active)
	{
		standing = (char)g_game_results_teams[team].standing;
	}
	return standing;
}

/* a player's name, a wide string (empty when there is none) */
// @retail 0x00196ca0
void *game_results_get_player_name(long player)
{
	void *name = (void *)L"";  /* the empty string at 0x450aac */
	if (g_game_results_valid && g_game_results_final && player != NONE && input_device(player)->active)
	{
		name = input_device(player)->data;
	}
	return name;
}

/* a player's identifier (the s_id_triplet at +2 of its entry) */
// @retail 0x00196ce0
void *game_results_get_player_identifier(long player)
{
	void *identifier = 0;
	if (g_game_results_valid && g_game_results_final && player != NONE && input_device(player)->active)
	{
		identifier = input_device(player)->participant_identity;
	}
	return identifier;
}

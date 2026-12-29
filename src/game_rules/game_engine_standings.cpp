// @flags /O2 /Ob1 /arch:SSE /Gr
/* The standings of a multiplayer game: the order of the players and teams, their ranks, and the events that
   tell who takes, loses or ties for the lead. The standings are a sorted list with the ranks (s_standings in
   globals.h). Players and teams are compared by lists of criteria, one after the other, until one tells them
   apart. A rank is twice the number counted ahead, plus 1 for a tie found, so 0 and 1 are both first place.
   Sorting tied teams by index can make the player rank calculation miss later players.
   Start at game_engine_refresh_round_leaders, at the end. */

#include "base_definitions.h"
#include "array_sort.h"
#include "game_loop.h"
#include "player_datum.h"
#include "record_pool_slot.h"
#include "game_variant_validation.h"
#include "globals.h"
#include "game_engine_events.h"
#include <string.h>
#include "game_engine_standings.h"
#include "game_engine_shared_rules.h"
#include "game_engine_team_lookup.h"
#include "game_engine_respawn_rules.h"
#include "game_engine_state_queries.h"

/* The criteria by which two players or two teams can be compared. */
enum e_rank_criterion
{
	_rank_stayed_in_game = 0,
	_rank_player_connected = 1,
	_rank_player_has_lives = 2,
	_rank_player_has_team = 3,
	_rank_player_wins = 4,
	_rank_player_round_score = 5,
	_rank_player_total_score = 6,
	_rank_player_kills = 7,
	_rank_player_deaths = 8,
	_rank_player_assists = 9,
	_rank_team_has_members = 10,
	_rank_team_in_play = 11,
	_rank_team_wins = 12,
	_rank_team_round_score = 13,
	_rank_team_total_score = 14,
	_rank_team_kills = 15,
	_rank_team_deaths = 16,
	_rank_team_assists = 17,
	_rank_team_index = 18,
	_rank_end = 0xff /* ends a list of criteria */
};

enum
{
	k_team_batch = 4, /* teams tested in one pass of a loop */
	k_rank_tie_flag = 1,
	k_second_place_rank = 2
};

/* What the sorter hands on to the comparison of two players or teams. */
struct s_score_sort_context
{
	const byte *criteria;
	bool break_ties_by_team_index;
};

// Returns true if a multiplayer engine is present and the game variant enables teams.
PRIVATE inline bool score_has_teams(void)
{
	bool result = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game->rule_flags & k_variant_teams_flag;
	return result;
}

// Compares two teams by one criterion. A positive result puts the second team ahead, a negative one the first.
// Only the sort of the standings breaks ties by team index.
// @retail 0x23f990
long game_engine_compare_team_criterion(long first, long second, char criterion, bool break_ties_by_team_index)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	// The team and player comparisons need the full table of player and team statistics.
	// g_multiplayer_match_state->score_view names only the round scores.
	// Both use the byte offset of s_game_engine_globals::statborg to match the original's code.
	s_statborg *table = 0;
	if (engine)
		table = (s_statborg *)((byte *)g_multiplayer_match_state + offsetof(s_game_engine_globals, statborg));
	long result = 0;
	if (first != NONE && second != NONE && score_has_teams() && first != second)
	{
		switch (criterion)
		{
		case _rank_team_has_members:
			result = (game_engine_team_has_players(second) ? 1L : 0L) - (game_engine_team_has_players(first) ? 1L : 0L);
			break;
		case _rank_team_in_play:
			result = (long)!game_engine_team_is_eliminated(second) - (long)!game_engine_team_is_eliminated(first);
			break;
		case _rank_team_wins:
			result = table->teams[second].rounds_won - table->teams[first].rounds_won;
			break;
		case _rank_team_round_score:
			result = table->teams[second].round_score - table->teams[first].round_score;
			break;
		case _rank_team_total_score:
			// Compare total plus round score. During the finish countdown the last round can already be in both.
			result = table->teams[second].total_score - table->teams[first].total_score
				- table->teams[first].round_score + table->teams[second].round_score;
			break;
		case _rank_team_kills:
			result = table->teams[second].kills - table->teams[first].kills;
			break;
		case _rank_team_deaths:
			result = table->teams[first].deaths - table->teams[second].deaths;
			break;
		case _rank_team_assists:
			result = table->teams[second].assists - table->teams[first].assists;
			break;
		case _rank_team_index:
			if (break_ties_by_team_index)
				result = first - second;
			break;
		}
	}
	return result;
}

// Compares two teams until one criterion decides the order. Returns 0 for a tie.
// @retail 0x23fba0
long game_engine_compare_teams(const byte *criteria, long first, long second, bool break_ties_by_team_index)
{
	long result = 0;
	for (dword i = 0; criteria[i] != _rank_end; i++)
	{
		result = game_engine_compare_team_criterion(first, second, criteria[i], break_ties_by_team_index);
		if (result)
			break;
	}
	return result;
}

// Tells the sorter whether the first team belongs after the second.
// @retail 0x23fc10
bool __stdcall scoreboard_team_is_after(word first, word second, const void *context)
{
	const s_score_sort_context *sort = (const s_score_sort_context *)context;
	return game_engine_compare_teams(sort->criteria, (short)first, (short)second, sort->break_ties_by_team_index) > 0;
}

/* Puts a player who has left behind one who has not. */
PRIVATE inline long score_inactive_player_order(const s_player_datum *first, const s_player_datum *second)
{
	return (long)!((dword)second->flags >> k_player_has_left_bit & 1) - (long)!((dword)first->flags >> k_player_has_left_bit & 1);
}

// Returns the player at the slot given by the low 16 bits without checking the slot's reuse count.
PRIVATE inline s_player_datum *score_player_at(long identifier)
{
	return (s_player_datum *)g_player_records->data + (identifier & k_player_slot_mask);
}

// Compares two players by one criterion, or their teams if it is a team criterion.
// A positive result puts the second player ahead, a negative one the first. Zero is a tie.
// @retail 0x23f760
long __stdcall game_engine_compare_player_criterion(long first, long second, char criterion, bool break_ties_by_team_index)
{
	// As in the team comparison, the byte offset reaches &game_engine_multiplayer_state()->statborg.
	s_statborg *table = 0;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		table = (s_statborg *)((byte *)g_multiplayer_match_state + offsetof(s_game_engine_globals, statborg));
	s_player_datum *first_player = score_player_at(first);
	s_player_datum *second_player = score_player_at(second);
	long result = 0;
	switch (criterion)
	{
	case _rank_stayed_in_game:
		if (!game_engine_is_team_game())
			result = score_inactive_player_order(first_player, second_player);
		break;
	case _rank_player_connected:
		{
			long first_connected = (dword)first_player->flags & k_player_connected_flag;
			long second_connected = (dword)second_player->flags & k_player_connected_flag;
			result = second_connected - first_connected;
		}
		break;
	case _rank_player_has_lives:
		result = (long)!player_is_out_of_lives(second) - (long)!player_is_out_of_lives(first);
		break;
	case _rank_player_has_team:
		{
			long second_on_team = second_player->team != NONE;
			long first_on_team = first_player->team != NONE;
			result = second_on_team - first_on_team;
		}
		break;
	case _rank_player_wins:
		result = table->players[second & k_player_slot_mask].rounds_won - table->players[first & k_player_slot_mask].rounds_won;
		break;
	case _rank_player_round_score:
		result = table->players[second & k_player_slot_mask].round_score - table->players[first & k_player_slot_mask].round_score;
		break;
	case _rank_player_total_score:
		// As for teams, include the round score even after the final round has been added to the total.
		result = table->players[second & k_player_slot_mask].total_score - table->players[first & k_player_slot_mask].total_score
			- table->players[first & k_player_slot_mask].round_score + table->players[second & k_player_slot_mask].round_score;
		break;
	case _rank_player_kills:
		result = table->players[second & k_player_slot_mask].kills - table->players[first & k_player_slot_mask].kills;
		break;
	case _rank_player_deaths:
		result = table->players[first & k_player_slot_mask].deaths - table->players[second & k_player_slot_mask].deaths;
		break;
	case _rank_player_assists:
		result = table->players[second & k_player_slot_mask].assists - table->players[first & k_player_slot_mask].assists;
		break;
	case _rank_team_has_members:
	case _rank_team_in_play:
	case _rank_team_wins:
	case _rank_team_round_score:
	case _rank_team_total_score:
	case _rank_team_kills:
	case _rank_team_deaths:
	case _rank_team_assists:
	case _rank_team_index:
		result = game_engine_compare_team_criterion(first_player->team, second_player->team, criterion, break_ties_by_team_index);
		break;
	}
	return result;
}

// Compares two players until one criterion decides the order. Returns 0 for a tie.
// @retail 0x23fb60
long game_engine_compare_players(const byte *criteria, long first, long second, bool break_ties_by_team_index)
{
	long result = 0;
	for (dword i = 0; criteria[i] != _rank_end; i++)
	{
		result = game_engine_compare_player_criterion(first, second, criteria[i], break_ties_by_team_index);
		if (result)
			break;
	}
	return result;
}

// Tells the sorter whether the first player belongs after the second.
// @retail 0x23fbe0
bool __stdcall scoreboard_player_is_after(long first, long second, const void *context)
{
	const s_score_sort_context *sort = (const s_score_sort_context *)context;
	return game_engine_compare_players(sort->criteria, first, second, sort->break_ties_by_team_index) > 0;
}

// Each list holds the criteria in the order they are compared. The first one that differs decides.
// In a game without teams, the first criterion puts players who have left behind the others. The second puts
// players who are out of lives behind those who are not. The third puts players without a team behind those on
// a team. So a player out of lives can rank behind one from a team with a lower score. Team results come before
// the scores of the players themselves.
PRIVATE const byte g_game_engine_final_criteria_table[] =
{
	_rank_stayed_in_game, _rank_player_has_lives, _rank_player_has_team, _rank_team_has_members,
	_rank_team_wins, _rank_team_total_score, _rank_team_index, _rank_player_wins,
	_rank_player_total_score, _rank_end
};
PRIVATE const byte g_game_engine_tiebreaker_criteria_table[] =
{
	_rank_stayed_in_game, _rank_player_has_lives, _rank_player_has_team, _rank_team_has_members,
	_rank_team_wins, _rank_team_total_score, _rank_team_kills, _rank_team_deaths, _rank_team_assists,
	_rank_team_index, _rank_player_wins, _rank_player_total_score, _rank_player_kills,
	_rank_player_deaths, _rank_player_assists, _rank_end
};
PRIVATE const byte g_game_engine_round_ranking_criteria[] =
{
	_rank_stayed_in_game, _rank_player_has_lives, _rank_player_has_team, _rank_team_has_members,
	_rank_team_round_score, _rank_team_index, _rank_player_round_score, _rank_end
};
PRIVATE const byte g_game_engine_empty_ranking_criteria[] =
{
	_rank_end
};

// Returns the list of criteria for the requested standings mode, or an empty list for an unknown mode.
// Only the whole-game standings use the variant option to settle ties by kills, deaths and assists.
PRIVATE inline const byte *score_criteria(long mode)
{
	const byte *criteria;
	switch (mode)
	{
	case _rank_current_round:
		criteria = g_game_engine_round_ranking_criteria;
		break;
	case _rank_whole_game:
		if ((bool)((g_current_game->rule_flags >> _variant_tiebreaker_bit) & 1))
			criteria = g_game_engine_tiebreaker_criteria_table;
		else
			criteria = g_game_engine_final_criteria_table;
		break;
	default:
		criteria = g_game_engine_empty_ranking_criteria;
		break;
	}
	return criteria;
}

// Returns the team's rank among all eight teams: twice the number of teams ahead of it, plus 1 if it is tied.
// So 0 is first, 1 tied first, 2 second and 3 tied second.
// @retail 0x23f360
long game_engine_get_team_rank(long team, long mode)
{
	long tied = 0;
	long better = 0;
	const byte *criteria = score_criteria(mode);
	long i = 0;
	do
	{
		if (team != i)
		{
			long order = game_engine_compare_teams(criteria, team, i, false);
			if (order > 0)
				better++;
			else if (order == 0)
				tied++;
		}
		i++;
	}
	while (i < k_variant_team_limit);
	return (tied > 0) + 2 * better;
}

// Returns the rank of a team among those in the standings. The teams in it are sorted, so the first one behind
// ends the count.
// @retail 0x23fd10
long scoreboard_get_team_rank(long mode, long team, const s_standings *standings)
{
	long better = 0;
	long tied = 0;
	const byte *criteria = score_criteria(mode);
	for (long i = 0; i < standings->team_count; i++)
	{
		long other = standings->teams[i];
		if (team != other)
		{
			long order = game_engine_compare_teams(criteria, team, other, false);
			if (order > 0)
				better++;
			else if (order == 0)
				tied++;
			else
				break;
		}
	}
	return (tied > 0) + 2 * better;
}

// Returns the rank of a player among those in the standings. The count ends at the first player behind.
// The order of the standings can break team ties by index, but this comparison does not.
// @retail 0x23fc40
long scoreboard_get_player_rank(long mode, long player, const s_standings *standings)
{
	long better = 0;
	long tied = 0;
	const byte *criteria = score_criteria(mode);
	for (long i = 0; i < standings->player_count; i++)
	{
		long other = standings->players[i];
		if (player != other)
		{
			long order = 0;
			const byte *criterion = criteria;
			while (*criterion != _rank_end)
			{
				order = game_engine_compare_player_criterion(player, other, *criterion, false);
				if (order)
					break;
				criterion++;
			}
			if (order > 0)
				better++;
			else if (order == 0)
				tied++;
			else
				break;
		}
	}
	return (tied > 0) + 2 * better;
}

// Returns the next occupied player record, or null at the end. *cursor is NONE for the first call and keeps the
// slot number for the next one. *player_index receives the full player index: the slot in the low 16 bits and,
// above it, the record's salt, a number that tells apart the players who use the same slot one after another.
PRIVATE __forceinline byte *score_next_entry(s_record_pool *pool, long *cursor, long *player_index)
{
	long slot = data_next_absolute_index_inlined(pool, *cursor + 1);
	if (slot == NONE)
		return NULL;
	s_record_pool_slot *entry = RECORD_POOL_SLOT_AT(pool, slot);
	*cursor = slot;
	*player_index = (entry->salt << k_record_pool_salt_shift) | slot;
	return (byte *)entry;
}

// Returns the rank of a player among all: twice the number of players ahead, plus 1 for a tie. Players on the
// excluded team do not count; with NONE that is those without a team.
// @retail 0x23f260
long game_engine_get_player_rank(long player, long excluded_team, long mode)
{
	long better = 0;
	long tied = 0;
	const byte *criteria = score_criteria(mode);
	s_record_pool *pool = g_player_records;
	long cursor = NONE;
	long other;
	byte *entry;
	while ((entry = score_next_entry(pool, &cursor, &other)) != NULL)
	{
		if (player != other && ((s_player_datum *)entry)->team != (short)excluded_team)
		{
			long order = game_engine_compare_players(criteria, player, other, false);
			if (order > 0)
				better++;
			else if (order == 0)
				tied++;
		}
	}
	return (tied > 0) + 2 * better;
}

/* Returns true if the game uses teams and this team has had a player in the match.
   The team still counts after all its players leave. */
PRIVATE inline bool score_team_present(long team)
{
	bool result = false;
	if (score_has_teams() && team >= 0 && team < k_variant_team_limit)
		result = (g_multiplayer_match_state->participating_teams & (1 << team)) != 0;
	return result;
}

// Fills the standings with all players and participating teams, sorted and with their ranks.
// With break_ties_by_team_index set, the lower team index comes first when the other team criteria tie.
// Tied teams still share a place, because the ranks leave the index out. The count for a player's rank then
// ends at the first player behind, so a better player further down, on a tied team, can be missed.
// @retail 0x23f3e0
void game_engine_build_standings(s_standings *standings, long mode, bool break_ties_by_team_index)
{
	const byte *criteria = score_criteria(mode);
	s_record_pool *pool = g_player_records;
	standings->player_count = 0;
	standings->team_count = 0;
	long cursor = NONE;
	long player;
	while (score_next_entry(pool, &cursor, &player) != NULL)
	{
		standings->players[standings->player_count++] = player;
	}
	// Rank every player, including those who left.
	s_score_sort_context player_context;
	player_context.criteria = criteria;
	player_context.break_ties_by_team_index = break_ties_by_team_index;
	c_array_sorter sorter;
	sorter.sort_4byte(standings->players, standings->player_count, scoreboard_player_is_after, &player_context);
	for (long i = 0; i < standings->player_count; i++)
		standings->player_ranks[i] = (char)scoreboard_get_player_rank(mode, standings->players[i], standings);
	if (score_has_teams())
	{
		// Keep the four tests together so the compiler advances by a group of teams.
		for (long team = 0; team < k_variant_team_limit; team += k_team_batch)
		{
			if (score_team_present(team))
				standings->teams[standings->team_count++] = (short)team;
			if (score_team_present(team + 1))
				standings->teams[standings->team_count++] = (short)(team + 1);
			if (score_team_present(team + 2))
				standings->teams[standings->team_count++] = (short)(team + 2);
			if (score_team_present(team + 3))
				standings->teams[standings->team_count++] = (short)(team + 3);
		}
		s_score_sort_context team_context;
		team_context.criteria = criteria;
		team_context.break_ties_by_team_index = break_ties_by_team_index;
		sorter.sort_2byte((word *)standings->teams, standings->team_count, scoreboard_team_is_after, &team_context);
		for (long j = 0; j < standings->team_count; j++)
			standings->team_ranks[j] = (char)scoreboard_get_team_rank(mode, standings->teams[j], standings);
	}
}

/* Returns the team's rank in the standings, or NONE if no slot matches.
   Searches all eight slots, even past team_count. */
PRIVATE inline char score_team_rank(const s_standings *standings, short identifier)
{
	long rank = NONE;
	for (long i = 0; i < k_variant_team_limit; i++)
	{
		if (identifier == standings->teams[i])
		{
			rank = standings->team_ranks[i];
			break;
		}
	}
	return (char)rank;
}

/* Returns the player's rank in the standings, or NONE if no slot matches.
   Searches all sixteen slots, even past player_count. */
PRIVATE inline char score_player_rank(const s_standings *standings, long identifier)
{
	long rank = NONE;
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		if (identifier == standings->players[i])
		{
			rank = standings->player_ranks[i];
			break;
		}
	}
	return (char)rank;
}

// Sends events for players or teams that take, lose or tie for the lead.
// A missing rank in either set of standings suppresses the announcement.
// Distributed clients send no announcements.
// @retail 0x23fdd0
void __stdcall game_engine_send_lead_events(const s_standings *previous, const s_standings *current)
{
	bool teams = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		teams = TEST_FIELD_BIT(g_current_game->variant_flags.teams_enabled);
	// Existing leaders can fall behind or take sole possession of first place. A rank divided by 2 is the place,
	// with 0 for the first.
	long previous_count = teams ? previous->team_count : previous->player_count;
	for (long i = 0; i < previous_count; i++)
	{
		char previous_rank = teams ? previous->team_ranks[i] : previous->player_ranks[i];
		if (previous_rank / 2 > 0)
			break;
		char current_rank;
		if (teams)
			current_rank = score_team_rank(current, previous->teams[i]);
		else
			current_rank = score_player_rank(current, previous->players[i]);
		bool previous_tied = (previous_rank & k_rank_tie_flag) != 0;
		long event_code = NONE;
		if (current_rank != NONE)
		{
			bool current_top = current_rank < k_second_place_rank;
			bool current_tied = current_top && current_rank == k_rank_tie_flag;
			if (current_top)
			{
				if (previous_tied && !current_tied)
					event_code = teams ? _match_event_team_took_lead : _match_event_player_took_lead;
			}
			else
				event_code = teams ? _match_event_team_lost_lead : _match_event_player_lost_lead;
		}
		if (event_code != NONE)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, _game_event_group_general, event_code);
			if (teams)
				event.cause_team = previous->teams[i];
			else
				event.cause_player_index = previous->players[i];
			game_engine_event_send_inline(&event);
		}
	}

	// Announce players or teams moving up from below first place. Games scored in seconds omit the tie announcement.
	long current_count = teams ? current->team_count : current->player_count;
	for (long j = 0; j < current_count; j++)
	{
		long current_rank = teams ? current->team_ranks[j] : current->player_ranks[j];
		if (current_rank >= k_second_place_rank)
			break;
		char previous_rank;
		if (teams)
			previous_rank = score_team_rank(previous, current->teams[j]);
		else
			previous_rank = score_player_rank(previous, current->players[j]);
		long event_code = NONE;
		if (previous_rank != NONE && previous_rank >= k_second_place_rank)
		{
			if (current_rank == k_rank_tie_flag)
			{
				long engine_index = g_current_game->engine_index;
				if (engine_index != _match_engine_oddball && engine_index != _match_engine_king_of_the_hill && engine_index != _match_engine_territories)
					event_code = teams ? _match_event_team_tied_lead : _match_event_player_tied_lead;
			}
			else
				event_code = teams ? _match_event_team_took_lead : _match_event_player_took_lead;
		}
		if (event_code != NONE)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, _game_event_group_general, event_code);
			if (teams)
				event.cause_team = current->teams[j];
			else
				event.cause_player_index = current->players[j];
			game_engine_event_send_inline(&event);
		}
	}
}

// Rebuilds the round standings and announces changes in the lead after a score change.
// Saves the new standings and clears the score change flag so the next tick does not repeat the announcements.
// @retail 0x23f6e0
void game_engine_refresh_round_leaders()
{
	s_standings standings;
	s_game_engine_globals *globals = game_engine_multiplayer_state();
	if (g_game_engine_table[globals->engine_index] && globals->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client || globals->requested_round_state == _match_round_active) &&
		(globals->flags & k_scores_changed))
	{
		game_engine_build_standings(&standings, _rank_current_round, false);
		game_engine_send_lead_events(&game_engine_multiplayer_state()->previous_standings, &standings);
		memcpy(&game_engine_multiplayer_state()->previous_standings, &standings, sizeof(standings));
		game_engine_multiplayer_state()->flags &= ~k_scores_changed;
	}
}

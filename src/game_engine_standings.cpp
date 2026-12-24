// @flags /O2 /Ob1 /arch:SSE /Gr
/* The standings of a multiplayer game: the order of the players and teams, their ranks, and the events that
   tell who takes, loses or ties for the lead. Players and teams are compared by lists of criteria, one
   after the other, until one tells them apart. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_events.h"
#include <string.h>

/* The scores of the match. In a player's values, 2 is the score of the round, 3 the score of the rounds
   before, 4 the kills, 5 the deaths, 8 the assists and 9 the rounds won. In a team's values the same are 0,
   1, 2, 3, 6 and 7. */
struct s_score_player_entry
{
	short values[14];
};

struct s_score_team_entry
{
	short values[9];
};

struct s_score_table
{
	s_score_player_entry players[16];
	dword field_1c0;
	s_score_team_entry teams[8];
};

/* The players and teams, each in the order of their standing, with their ranks. A rank is twice the number
   of those ahead, plus 1 for a tie. */
struct s_score_display
{
	long players[16];
	short teams[8];
	char player_ranks[16];
	char team_ranks[8];
	short player_count;
	short team_count;
};

/* What the sorter hands on to the comparisons. */
struct s_score_sort_context
{
	const byte *criteria;
	bool fallback;
};

bool game_engine_team_is_eliminated(long team);
bool game_engine_team_has_players(long team);
bool player_is_out_of_lives(long player_index);
bool game_engine_is_team_game();

/* Whether the game has teams. */
PRIVATE inline bool score_has_teams(void)
{
	bool result = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = ((byte *)g_current_game_options)[0x184] & 1;
	return result;
}

// Compares two teams by one criterion. The result is above 0 if the second is ahead, below 0 if the first
// is. Ahead are, by criterion: 10 a team with players, 11 one that is not eliminated, 12 more rounds won,
// 13 the higher score of the round, 14 the higher score of all rounds, 15 more kills, 16 fewer deaths, 17
// more assists, and with fallback 18 the lower team index, which gives tied teams a fixed order.
// @retail 0x23f990
long game_engine_compare_team_criterion(long first, long second, char criterion, bool fallback)
{
	c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	s_score_table *table = 0;
	if (engine)
		table = (s_score_table *)((byte *)g_multiplayer_match_state + 0x304);
	long result = 0;
	if (first != NONE && second != NONE && score_has_teams() && first != second)
	{
		switch (criterion)
		{
		case 10:
			result = (game_engine_team_has_players(second) ? 1L : 0L) - (game_engine_team_has_players(first) ? 1L : 0L);
			break;
		case 11:
			result = (long)!game_engine_team_is_eliminated(second) - (long)!game_engine_team_is_eliminated(first);
			break;
		case 12:
			result = table->teams[second].values[7] - table->teams[first].values[7];
			break;
		case 13:
			result = table->teams[second].values[0] - table->teams[first].values[0];
			break;
		case 14:
			result = table->teams[second].values[1] - table->teams[first].values[1]
				- table->teams[first].values[0] + table->teams[second].values[0];
			break;
		case 15:
			result = table->teams[second].values[2] - table->teams[first].values[2];
			break;
		case 16:
			result = table->teams[first].values[3] - table->teams[second].values[3];
			break;
		case 17:
			result = table->teams[second].values[6] - table->teams[first].values[6];
			break;
		case 18:
			if (fallback)
				result = first - second;
			break;
		}
	}
	return result;
}

// Compares two teams by a list of criteria that ends with 0xff. Returns 0 for a tie.
// @retail 0x23fba0
long game_engine_compare_teams(const byte *criteria, long first, long second, bool fallback)
{
	long result = 0;
	for (dword i = 0; criteria[i] != 0xff; i++)
	{
		result = game_engine_compare_team_criterion(first, second, criteria[i], fallback);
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
	return game_engine_compare_teams(sort->criteria, (short)first, (short)second, sort->fallback) > 0;
}

/* A player of g_player_records. Bit 0 of flags is set for an active player, bit 1 for one who has left. */
struct s_score_player_view
{
	word identifier;
	byte flags;
	byte unknown03[0xc0 - 3];
	char team;
	byte unknownc1[0x21c - 0xc1];
};

/* Puts a player who has left behind one who has not. */
PRIVATE inline long score_inactive_player_order(const s_score_player_view *first, const s_score_player_view *second)
{
	return (long)!((dword)second->flags >> 1 & 1) - (long)!((dword)first->flags >> 1 & 1);
}

PRIVATE inline s_score_player_view *score_player_at(long identifier)
{
	return (s_score_player_view *)g_player_records->data + (identifier & 0xffff);
}

// Compares two players by one criterion, with a result as for teams. Ahead are, by criterion: 0 a player
// who has not left (only in a game without teams), 1 an active player, 2 one who is not out of lives, 3 one
// who has a team, 4 more rounds won, 5 the higher score of the round, 6 the higher score of all rounds, 7
// more kills, 8 fewer deaths, 9 more assists. The criteria from 10 on compare their teams.
// @retail 0x23f760
long __stdcall game_engine_compare_player_criterion(long first, long second, char criterion, bool fallback)
{
	s_score_table *table = 0;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		table = (s_score_table *)((byte *)g_multiplayer_match_state + 0x304);
	s_score_player_view *a = score_player_at(first);
	s_score_player_view *b = score_player_at(second);
	long result = 0;
	switch (criterion)
	{
	case 0:
		if (!game_engine_is_team_game())
			result = score_inactive_player_order(a, b);
		break;
	case 1:
		{
			long first_flag = (dword)a->flags & 1;
			long second_flag = (dword)b->flags & 1;
			result = second_flag - first_flag;
		}
		break;
	case 2:
		result = (long)!player_is_out_of_lives(second) - (long)!player_is_out_of_lives(first);
		break;
	case 3:
		{
			long second_valid = b->team != -1;
			long first_valid = a->team != -1;
			result = second_valid - first_valid;
		}
		break;
	case 4:
		result = table->players[second & 0xffff].values[9] - table->players[first & 0xffff].values[9];
		break;
	case 5:
		result = table->players[second & 0xffff].values[2] - table->players[first & 0xffff].values[2];
		break;
	case 6:
		result = table->players[second & 0xffff].values[3] - table->players[first & 0xffff].values[3]
			- table->players[first & 0xffff].values[2] + table->players[second & 0xffff].values[2];
		break;
	case 7:
		result = table->players[second & 0xffff].values[4] - table->players[first & 0xffff].values[4];
		break;
	case 8:
		result = table->players[first & 0xffff].values[5] - table->players[second & 0xffff].values[5];
		break;
	case 9:
		result = table->players[second & 0xffff].values[8] - table->players[first & 0xffff].values[8];
		break;
	case 10: case 11: case 12: case 13: case 14: case 15: case 16: case 17: case 18:
		result = game_engine_compare_team_criterion(a->team, b->team, criterion, fallback);
		break;
	}
	return result;
}

// Compares two players by a list of criteria that ends with 0xff. Returns 0 for a tie.
// @retail 0x23fb60
long game_engine_compare_players(const byte *criteria, long first, long second, bool fallback)
{
	long result = 0;
	for (dword i = 0; criteria[i] != 0xff; i++)
	{
		result = game_engine_compare_player_criterion(first, second, criteria[i], fallback);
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
	return game_engine_compare_players(sort->criteria, first, second, sort->fallback) > 0;
}

/* The lists of criteria: for the whole game, for the whole game with ties broken by kills, deaths and
   assists, for the current round, and an empty one that makes all equal. */
PRIVATE const byte g_game_engine_final_criteria_table[] = {0, 2, 3, 10, 12, 14, 18, 4, 6, 0xff};
PRIVATE const byte g_game_engine_tiebreaker_criteria_table[] = {0, 2, 3, 10, 12, 14, 15, 16, 17, 18, 4, 6, 7, 8, 9, 0xff};
PRIVATE const byte g_game_engine_round_ranking_criteria[] = {0, 2, 3, 10, 13, 18, 5, 0xff};
PRIVATE const byte g_game_engine_empty_ranking_criteria[] = {0xff};

/* The criteria for a mode: 0 ranks by the current round, 1 by the whole game. Bit 4 of the options at 0x184
   asks for ties to be broken. */
PRIVATE inline const byte *score_criteria(long mode)
{
	const byte *criteria;
	switch (mode)
	{
	case 0:
		criteria = g_game_engine_round_ranking_criteria;
		break;
	case 1:
		if ((bool)((*(dword *)((byte *)g_current_game_options + 0x184) >> 4) & 1))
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

// Returns the rank of a team among all eight: twice the number of teams ahead, plus 1 for a tie.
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
	} while (i < 8);
	return (tied > 0) + 2 * better;
}

// Returns the rank of a team among those in the display. They are sorted, so the first one behind ends the
// count.
// @retail 0x23fd10
long scoreboard_get_team_rank(long mode, long team, const s_score_display *display)
{
	long better = 0;
	long tied = 0;
	const byte *criteria = score_criteria(mode);
	for (long i = 0; i < display->team_count; i++)
	{
		long other = display->teams[i];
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

// Returns the rank of a player among those in the display, in the same way.
// @retail 0x23fc40
long scoreboard_get_player_rank(long mode, long player, const s_score_display *display)
{
	long better = 0;
	long tied = 0;
	const byte *criteria = score_criteria(mode);
	for (long i = 0; i < display->player_count; i++)
	{
		long other = display->players[i];
		if (player != other)
		{
			long order = 0;
			const byte *criterion = criteria;
			while (*criterion != 0xff)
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

/* The first used place in the pool from index on, or NONE. */
PRIVATE inline long score_next_player(s_record_pool *data, long index)
{
	if (index >= 0)
	{
		for (; index < data->high_water_index; index++)
		{
			if (data->bitmap[index >> 5] & (1 << (index & 0x1f)))
				return index;
		}
	}
	return NONE;
}

/* Moves the cursor to the next player and returns the record, or null after the last. datum gets the player
   index. */
PRIVATE __forceinline byte *score_next_entry(s_record_pool *data, long *cursor, long *datum)
{
	long i = score_next_player(data, *cursor + 1);
	if (i == NONE)
		return NULL;
	byte *entry = data->data + data->size * i;
	*cursor = i;
	*datum = (*(short *)entry << 16) | i;
	return entry;
}

// Returns the rank of a player among all: twice the number of players ahead, plus 1 for a tie. Players on the
// excluded team do not count; with NONE that is those without a team.
// @retail 0x23f260
long game_engine_get_player_rank(long player, long excluded_team, long mode)
{
	long better = 0;
	long tied = 0;
	const byte *criteria = score_criteria(mode);
	s_record_pool *data = g_player_records;
	long cursor = NONE;
	long other;
	byte *entry;
	while ((entry = score_next_entry(data, &cursor, &other)) != NULL)
	{
		if (player != other && ((s_score_player_view *)entry)->team != (short)excluded_team)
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

#include "array_sort.h"

/* Whether a team has had a player in this match, also if all of them have left. */
PRIVATE inline bool score_team_present(long team)
{
	bool result = false;
	if (score_has_teams() && team >= 0 && team < 8)
		result = (g_multiplayer_match_state->we & (1 << team)) != 0;
	return result;
}

// Fills the display with all players and, in a game with teams, all teams that have had players, sorted and
// with their ranks. For mode see score_criteria. fallback only affects the order, not the ranks. The loop
// over the teams in steps of four is written this way to match the original's code.
// @retail 0x23f3e0
void game_engine_build_standings(s_score_display *display, long mode, bool fallback)
{
	const byte *criteria = score_criteria(mode);
	s_record_pool *data = g_player_records;
	display->player_count = 0;
	display->team_count = 0;
	long cursor = NONE;
	long player;
	while (score_next_entry(data, &cursor, &player) != NULL)
	{
		display->players[display->player_count++] = player;
	}
	s_score_sort_context player_context;
	player_context.criteria = criteria;
	player_context.fallback = fallback;
	c_array_sorter sorter;
	sorter.sort_4byte(display->players, display->player_count, scoreboard_player_is_after, &player_context);
	for (long i = 0; i < display->player_count; i++)
		display->player_ranks[i] = (char)scoreboard_get_player_rank(mode, display->players[i], display);
	if (score_has_teams())
	{
		for (long team = 0; team < 8; team += 4)
		{
			if (score_team_present(team))
				display->teams[display->team_count++] = (short)team;
			if (score_team_present(team + 1))
				display->teams[display->team_count++] = (short)(team + 1);
			if (score_team_present(team + 2))
				display->teams[display->team_count++] = (short)(team + 2);
			if (score_team_present(team + 3))
				display->teams[display->team_count++] = (short)(team + 3);
		}
		s_score_sort_context team_context;
		team_context.criteria = criteria;
		team_context.fallback = fallback;
		sorter.sort_2byte((word *)display->teams, display->team_count, scoreboard_team_is_after, &team_context);
		for (long j = 0; j < display->team_count; j++)
			display->team_ranks[j] = (char)scoreboard_get_team_rank(mode, display->teams[j], display);
	}
}

/* The rank of a team in the display, or NONE if it is not there. */
PRIVATE inline char score_team_rank(const s_score_display *display, short identifier)
{
	long rank = NONE;
	for (long i = 0; i < 8; i++)
	{
		if (identifier == display->teams[i])
		{
			rank = display->team_ranks[i];
			break;
		}
	}
	return (char)rank;
}

/* The rank of a player in the display, or NONE if the player is not there. */
PRIVATE inline char score_player_rank(const s_score_display *display, long identifier)
{
	long rank = NONE;
	for (long i = 0; i < 16; i++)
	{
		if (identifier == display->players[i])
		{
			rank = display->player_ranks[i];
			break;
		}
	}
	return (char)rank;
}

// Compares two standings and sends an event for each player or team whose place at the top changed. The
// subtypes are 25 for taking the lead alone, 27 for losing it and 29 for a new tie, plus 1 each for a team.
// The games with a ball, a hill or territories (3, 4 and 8) do not announce a tie.
// @retail 0x23fdd0
void __stdcall game_engine_send_lead_events(const s_score_display *previous, const s_score_display *current)
{
	bool teams = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		teams = TEST_FIELD_BIT(g_current_game_options->variant_flags.bit0);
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
		bool previous_tied = (previous_rank & 1) != 0;
		long event_code = NONE;
		if (current_rank != -1)
		{
			bool current_top = current_rank < 2;
			bool current_tied = current_top && current_rank == 1;
			if (current_top)
			{
				if (previous_tied && !current_tied)
					event_code = 25 + (teams != false);
			}
			else
				event_code = 27 + (teams != false);
		}
		if (event_code != NONE)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, event_code);
			if (teams)
				event.cause_team = previous->teams[i];
			else
				event.cause_player_index = previous->players[i];
			game_engine_event_send_inline(&event);
		}
	}
	long current_count = teams ? current->team_count : current->player_count;
	for (long j = 0; j < current_count; j++)
	{
		long current_rank = teams ? current->team_ranks[j] : current->player_ranks[j];
		if (current_rank >= 2)
			break;
		char previous_rank;
		if (teams)
			previous_rank = score_team_rank(previous, current->teams[j]);
		else
			previous_rank = score_player_rank(previous, current->players[j]);
		long event_code = NONE;
		if (previous_rank != -1 && previous_rank >= 2)
		{
			if (current_rank == 1)
			{
				long mode = g_current_game_options->engine_index;
				if (mode != 3 && mode != 4 && mode != 8)
					event_code = 29 + (teams != false);
			}
			else
				event_code = 25 + (teams != false);
		}
		if (event_code != NONE)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, event_code);
			if (teams)
				event.cause_team = current->teams[j];
			else
				event.cause_player_index = current->players[j];
			game_engine_event_send_inline(&event);
		}
	}
}

// While a round is played, makes new standings if a score has changed (bit 5 of the first flags of the
// match), sends the events for a new leader and keeps the standings at 0x74 of the match for the next
// comparison.
// @retail 0x23f6e0
void game_engine_refresh_round_leaders()
{
	s_score_display display;
	s_mp_globals *globals = g_multiplayer_match_state;
	if (g_game_engine_table[globals->engine_index] && globals->round_state == 1 &&
		(g_current_game_options->mode == 4 || globals->requested_round_state == 1) && (*(dword *)globals & 0x20))
	{
		game_engine_build_standings(&display, 0, false);
		game_engine_send_lead_events((s_score_display *)((byte *)g_multiplayer_match_state + 0x74), &display);
		memcpy((byte *)g_multiplayer_match_state + 0x74, &display, sizeof(display));
		*(dword *)g_multiplayer_match_state &= ~0x20;
	}
}

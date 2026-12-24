// @flags /O2 /Gr
/* GAME_RESULTS_RECORDING.CPP: game speed (input/player state accessors and a
   clamped counter update) */

#include "base_definitions.h"
#include "globals.h"
#include "input_record.h"
#include <string.h>
#include <time.h>

struct s_game_results_event_words
{
	dword data[9];
};



#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Gets the team of a player from the final results, or -1.
// @retail 0x196d20
long game_results_get_player_team(long index)
{
	long result = NONE;
	if (g_game_results.final && index != NONE && g_game_results_player_records.entries[index].active)
		result = g_game_results_player_records.entries[index].team_index;
	return result;
}

// Copies the emblem and colors of a player from the final results, or clears them.
// @retail 0x196d50
void game_results_get_player_appearance(long index, s_input_vector *out)
{
	if (g_game_results.final && index != NONE && g_game_results_player_records.entries[index].active)
	{
		*out = g_game_results_player_records.entries[index].vector;
		return;
	}
	memset(out, 0, sizeof(*out));
}

// Gets the matchmaking level of a player from the final results, or -1.
// @retail 0x196da0
long game_results_get_player_level(long index)
{
	long result = NONE;
	if (g_game_results.final && index != NONE && g_game_results_player_records.entries[index].active)
		result = g_game_results_player_records.entries[index].matchmaking_level;
	return result;
}

// Adds to the kills or deaths that a player has against one other player, held within the limits.
// @retail 0x196dd0
void game_results_add_versus_statistic(long b, long a, long c, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long i = a + (b * 16 + c) * 2;
		s_input_counter *counter = &(&g_game_results.counters.pairs[0][0][0])[i];
		long minimum = g_game_results_statistic_table[52 + a].minimum;
		long maximum = g_game_results_statistic_table[52 + a].maximum;
		counter->value = PIN(counter->value + delta, minimum, maximum);
	}
}

// Adds to a statistic that a player has with one kind of damage, held within the limits.
// @retail 0x196e60
void game_results_add_category_statistic(long b, long a, long c, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long i = b * 0x1b5 + a + c * 8;
		s_input_counter *counter = &(&g_game_results.counters.groups[0][0x4e])[i];
		long minimum = g_game_results_statistic_table[45 + a].minimum;
		long maximum = g_game_results_statistic_table[45 + a].maximum;
		counter->value = PIN(counter->value + delta, minimum, maximum);
	}
}

// Turns the kind of damage in a damage code into the category its statistics are kept under.
// @retail 0x196ef0
long game_results_category_from_damage_type(byte code)
{
	long result = 0;
	switch (code & 0x3f)
	{
	case 0: result = 0; break;
	case 1: result = 1; break;
	case 2: result = 2; break;
	case 3: result = 3; break;
	case 4: result = 4; break;
	case 5: result = 5; break;
	case 6: result = 6; break;
	case 7: result = 7; break;
	case 8: result = 8; break;
	case 9: result = 9; break;
	case 10: result = 10; break;
	case 11: result = 11; break;
	case 12: result = 12; break;
	case 13: result = 13; break;
	case 14: result = 14; break;
	case 19: result = 15; break;
	case 15: result = 16; break;
	case 16: result = 17; break;
	case 17: result = 18; break;
	case 18: result = 19; break;
	case 20: result = 22; break;
	case 21: result = 23; break;
	case 22: result = 24; break;
	case 23: result = 25; break;
	case 24: result = 26; break;
	case 25: result = 40; break;
	case 26: result = 27; break;
	case 27: result = 28; break;
	case 28: result = 29; break;
	case 29: result = 30; break;
	case 30: result = 31; break;
	case 31: result = 32; break;
	case 32: result = 33; break;
	case 33: result = 34; break;
	case 34: result = 35; break;
	case 35: result = 36; break;
	case 36: result = 37; break;
	case 37: result = 38; break;
	case 38: result = 39; break;
	case 39: result = 20; break;
	case 40: result = 21; break;
	}
	return result;
}

// Adds to the number of one medal that a player earned, held within the limits.
// @retail 0x1970a0
void game_results_add_medal(long b, long a, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long i = b * 0x1b5 + a;
		s_input_counter *counter = &(&g_game_results.counters.groups[0][0x2d])[i];
		long minimum = g_game_results_statistic_table[54 + a].minimum;
		long maximum = g_game_results_statistic_table[54 + a].maximum;
		counter->value = PIN(counter->value + delta, minimum, maximum);
	}
}

// Stores an event in the results; after a thousand events the oldest are overwritten.
// @retail 0x197120
void game_results_append_event(const s_game_results_event_words *sample)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		dword i = g_game_results.sample_index;
		(*(s_game_results_event_words (*)[1000])g_game_results.samples)[i] = *sample;
		g_game_results.sample_index = (i + 1) % 1000;
	}
}

/* the events the results record: a kill (type 1, with both players'
   positions), and the type 2 and 3 events of one player with two values */
struct s_result_event
{
	byte type;
	byte player_index;
	byte other_player_index;
	byte unknown03;
	point3f position;
	union
	{
		point3f other_position;
		struct
		{
			long objective_index;
			long objective_type;
		};
	};
	long code;
	long time;
};


long game_results_category_from_damage_type(byte code);
bool player_get_body_position(long player_index, point3f *position);

// Records a kill: both players and their positions, the kind of damage and the time.
// @retail 0x197160
void game_results_record_kill(long player_index, long other_player_index, byte code)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		s_result_event event;
		memset((byte *)&event + 1, 0, sizeof(event) - 1);
		event.type = 1;

		event.player_index = (byte)player_index;
		event.other_player_index = (byte)other_player_index;
		event.time = time(NULL) - g_game_results_began_at.value;
		event.code = game_results_category_from_damage_type(code);
		if (player_get_body_position(player_index, &event.position) && player_get_body_position(other_player_index, &event.other_position))
			game_results_append_event((s_game_results_event_words *)&event);
	}
}

// Records where and when a player scored with a flag, and which flag it was.
// @retail 0x197210
void game_results_record_flag_score(long player_index, long value14, long value10)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		s_result_event event;
		memset((byte *)&event + 1, 0, sizeof(event) - 1);
		event.type = 3;

		event.player_index = (byte)player_index;
		event.other_player_index = 0xff;
		event.time = time(NULL) - g_game_results_began_at.value;
		event.objective_type = value14;
		event.objective_index = value10;
		if (player_get_body_position(player_index, &event.position))
			game_results_append_event((s_game_results_event_words *)&event);
	}
}

// Records, at most once a second, where a player holds the flag, bomb, ball or hill.
// @retail 0x1972a0
void game_results_record_objective_holder(long player_index, long value14, long value10)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		dword now = time(NULL);

		if (g_game_results.event_time - now > 3)
		{
			s_result_event event;
			memset((byte *)&event + 1, 0, sizeof(event) - 1);
			event.type = 2;

			event.player_index = (byte)player_index;
			event.other_player_index = 0xff;
			event.time = time(NULL) - g_game_results_began_at.value;
			event.objective_type = value14;
			event.objective_index = value10;
			if (player_get_body_position(player_index, &event.position))
				game_results_append_event((s_game_results_event_words *)&event);
			g_game_results.event_time = now;
		}
	}
}

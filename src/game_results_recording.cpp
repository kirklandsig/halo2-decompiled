// @flags /O2 /Gr
/* Records what happens in a multiplayer game into its results: medals, statistics by kind of damage and
   between two players, and a list of events with their places and times. Also reads the team, appearance
   and level of a player from the final results. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "globals.h"
#include "game_results_snapshot.h"
#include <string.h>
#include <time.h>
#include "game_results_recording.h"
#include "damage.h"
#include "game_results_record_and_updates.h"

enum
{
	k_first_damage_range = k_results_statistic_count,
	k_first_pair_range = k_first_damage_range + k_results_category_statistics,
	k_first_medal_range = k_first_pair_range + k_results_pair_statistics,
	_result_event_kill = 1,
	_result_event_objective_holder = 2,
	_result_event_flag_score = 3,
	k_no_other_player = 0xff,
	k_holder_time_threshold_seconds = 3
};

// These reporting codes also select kill announcements and medals in game_engine_shared_rules.cpp.
enum
{
	_damage_special_death = 1,
	_damage_collision = 2,
	_damage_melee_3 = 3,
	_damage_medal_pair_first = 0xd,
	_damage_medal_pair_second = 0xe,
	_damage_melee_14 = 0x14,
	_damage_sticky = 0x16,
	_damage_melee_17 = 0x17,
	_damage_melee_18 = 0x18,
	_damage_unannounced_without_attacker = 0x19,
	_damage_melee_1a = 0x1a
};

// A kill stores both positions. An objective event uses the second position for objective_index
// (team slot, 8 for neutral, ball slot, or NONE for a hill) and objective_type (1 flag, 2 bomb,
// 3 ball, 4 hill). Time is in seconds since the match began.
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
	long damage_category;
	long time_seconds;
};
CHECK_SIZE(s_result_event, 0x24);
CHECK_OFFSET(s_result_event, player_index, 1);

// Copy every event as whole words, including the unused bytes of the union.
struct s_game_results_event_words
{
	dword data[sizeof(s_result_event) / sizeof(dword)];
};
CHECK_SIZE(s_game_results_event_words, sizeof(s_result_event));

enum { k_results_event_count = sizeof(g_game_results.samples) / sizeof(s_result_event) };

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Gets the team of a player from the final results, or -1.
// @retail 0x196d20
long game_results_get_player_team(long index)
{
	long team_index = NONE;
	if (g_game_results.final && index != NONE && g_game_results_player_records.entries[index].active)
		team_index = g_game_results_player_records.entries[index].team_index;
	return team_index;
}

// Copies the model, colors and emblem of a player from the final results, or clears them.
// @retail 0x196d50
void game_results_get_player_appearance(long index, s_game_results_appearance *appearance)
{
	if (g_game_results.final && index != NONE && g_game_results_player_records.entries[index].active)
	{
		*appearance = g_game_results_player_records.entries[index].appearance;
		return;
	}
	memset(appearance, 0, sizeof(*appearance));
}

// Gets the player's adjusted skill level from the final results, or -1.
// The hopper skill level occupies the following short.
// @retail 0x196da0
long game_results_get_player_level(long index)
{
	long level = NONE;
	if (g_game_results.final && index != NONE && g_game_results_player_records.entries[index].active)
		level = g_game_results_player_records.entries[index].matchmaking_level;
	return level;
}

// Adds to the player's kills (0) or deaths (1) against this opponent within the statistic limits.
// @retail 0x196dd0
void game_results_add_versus_statistic(long player_index, long statistic_index, long opponent_index, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long counter_index = statistic_index +
			(player_index * (long)k_results_slot_count + opponent_index) * (long)k_results_pair_statistics;
		s_game_results_counter *counter = &(&g_game_results.counters.pairs[0][0][0])[counter_index];
		long minimum = g_game_results_statistic_table[(long)k_first_pair_range + statistic_index].minimum;
		long maximum = g_game_results_statistic_table[(long)k_first_pair_range + statistic_index].maximum;
		counter->value = PIN(counter->value + delta, minimum, maximum);
	}
}

// Damage category statistics run from kills (0) through headshots (6).
// @retail 0x196e60
void game_results_add_category_statistic(long player_index, long statistic_index, long damage_category, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long counter_index = player_index * (long)k_results_player_stride + statistic_index
			+ damage_category * (long)s_game_results_snapshot::k_damage_counter_stride;
		s_game_results_counter *counter =
			&(&g_game_results.counters.groups[0][s_game_results_snapshot::k_damage_counter_offset])[counter_index];
		long minimum = g_game_results_statistic_table[(long)k_first_damage_range + statistic_index].minimum;
		long maximum = g_game_results_statistic_table[(long)k_first_damage_range + statistic_index].maximum;
		counter->value = PIN(counter->value + delta, minimum, maximum);
	}
}

// Turns a damage code into the category its statistics are kept under. The low six bits select the kind of
// damage. Kinds above 40 use the same category as kind zero.
// @retail 0x196ef0
long game_results_category_from_damage_type(byte damage_code)
{
	long category = 0;
	switch (damage_code & (long)k_damage_reporting_mask)
	{
	// The first fifteen categories keep their reporting numbers.
	case 0:
		category = 0;
		break;
	case _damage_special_death:
		category = 1;
		break;
	case _damage_collision:
		category = 2;
		break;
	case _damage_melee_3:
		category = 3;
		break;
	case 4:
		category = 4;
		break;
	case 5:
		category = 5;
		break;
	case 6:
		category = 6;
		break;
	case 7:
		category = 7;
		break;
	case 8:
		category = 8;
		break;
	case 9:
		category = 9;
		break;
	case 10:
		category = 10;
		break;
	case 11:
		category = 11;
		break;
	case 12:
		category = 12;
		break;
	case _damage_medal_pair_first:
		category = 13;
		break;
	case _damage_medal_pair_second:
		category = 14;
		break;

	// Category 15 takes code 19, shifting the four preceding codes up one place.
	case 19:
		category = 15;
		break;
	case 15:
		category = 16;
		break;
	case 16:
		category = 17;
		break;
	case 17:
		category = 18;
		break;
	case 18:
		category = 19;
		break;

	// Codes 39 and 40 use categories 20 and 21, so codes 20 through 24 map to categories 22 through 26.
	case _damage_melee_14:
		category = 22;
		break;
	case 21:
		category = 23;
		break;
	case _damage_sticky:
		category = 24;
		break;
	case _damage_melee_17:
		category = 25;
		break;
	case _damage_melee_18:
		category = 26;
		break;

	// Code 25 maps to the last category used by this conversion.
	case _damage_unannounced_without_attacker:
		category = 40;
		break;
	case _damage_melee_1a:
		category = 27;
		break;
	case 27:
		category = 28;
		break;
	case 28:
		category = 29;
		break;
	case 29:
		category = 30;
		break;
	case 30:
		category = 31;
		break;
	case 31:
		category = 32;
		break;
	case 32:
		category = 33;
		break;
	case 33:
		category = 34;
		break;
	case 34:
		category = 35;
		break;
	case 35:
		category = 36;
		break;
	case 36:
		category = 37;
		break;
	case 37:
		category = 38;
		break;
	case 38:
		category = 39;
		break;

	// Fill the two slots skipped after category 19.
	case 39:
		category = 20;
		break;
	case 40:
		category = 21;
		break;
	}
	return category;
}

// Adds to the number of medal medal_index (0 to 31) that player_index earned, held within its limits.
// @retail 0x1970a0
void game_results_add_medal(long player_index, long medal_index, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long counter_index = player_index * (long)k_results_player_stride + medal_index;
		s_game_results_counter *counter =
			&(&g_game_results.counters.groups[0][s_game_results_snapshot::k_medal_counter_offset])[counter_index];
		long minimum = g_game_results_statistic_table[(long)k_first_medal_range + medal_index].minimum;
		long maximum = g_game_results_statistic_table[(long)k_first_medal_range + medal_index].maximum;
		counter->value = PIN(counter->value + delta, minimum, maximum);
	}
}

// Wrap to the oldest event when the buffer fills.
// @retail 0x197120
void game_results_append_event(const s_game_results_event_words *sample)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		dword event_index = g_game_results.sample_index;
		(*(s_game_results_event_words (*)[k_results_event_count])g_game_results.samples)[event_index] = *sample;
		g_game_results.sample_index = (event_index + 1) % (long)k_results_event_count;
	}
}

// Store the player slots in the event, but use the full player indices to find both positions.
// Each position can come from the current or previous unit. Skip the kill if either lookup fails.
// @retail 0x197160
void game_results_record_kill(long killer_index, long victim_index, byte damage_code)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		s_result_event event;
		memset((byte *)&event + (long)offsetof(s_result_event, player_index), 0,
			sizeof(event) - offsetof(s_result_event, player_index));
		event.type = _result_event_kill;

		event.player_index = (byte)killer_index;
		event.other_player_index = (byte)victim_index;
		event.time_seconds = time(NULL) - g_game_results_began_at.value;
		event.damage_category = game_results_category_from_damage_type(damage_code);
		if (player_get_body_position(killer_index, &event.position) &&
			player_get_body_position(victim_index, &event.other_position))
			game_results_append_event((s_game_results_event_words *)&event);
	}
}

// A flag score records the carrier's position and the flag slot, including the neutral slot.
// @retail 0x197210
void game_results_record_flag_score(long player_index, long objective_type, long objective_index)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		s_result_event event;
		memset((byte *)&event + (long)offsetof(s_result_event, player_index), 0,
			sizeof(event) - offsetof(s_result_event, player_index));
		event.type = _result_event_flag_score;

		event.player_index = (byte)player_index;
		event.other_player_index = k_no_other_player;
		event.time_seconds = time(NULL) - g_game_results_began_at.value;
		event.objective_type = objective_type;
		event.objective_index = objective_index;
		if (player_get_body_position(player_index, &event.position))
			game_results_append_event((s_game_results_event_words *)&event);
	}
}

// Records where a player holds a flag, bomb, ball or hill, at most once a second for all players together.
// Subtracting the current second from the previous one wraps past 3 as soon as the second advances.
// A failed position lookup still resets the timer.
// @retail 0x1972a0
void game_results_record_objective_holder(long player_index, long objective_type, long objective_index)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		dword now = time(NULL);

		if (g_game_results.event_time - now > k_holder_time_threshold_seconds)
		{
			s_result_event event;
			memset((byte *)&event + (long)offsetof(s_result_event, player_index), 0,
				sizeof(event) - offsetof(s_result_event, player_index));
			event.type = _result_event_objective_holder;

			event.player_index = (byte)player_index;
			event.other_player_index = k_no_other_player;
			event.time_seconds = time(NULL) - g_game_results_began_at.value;
			event.objective_type = objective_type;
			event.objective_index = objective_index;
			if (player_get_body_position(player_index, &event.position))
				game_results_append_event((s_game_results_event_words *)&event);
			g_game_results.event_time = now;
		}
	}
}

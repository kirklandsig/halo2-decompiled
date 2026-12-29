// @flags /O2 /Gr
/* Records medals, damage statistics, counts between players and events with their places and times.
   Start at game_results_record_kill to follow an event from the damage code and player positions
   to game_results_append_event. Counter updates take player slots, not full player indices.
   The first three functions read a player's team, appearance and level from the final results. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "globals.h"
#include "game_results_snapshot.h"
#include <string.h>
#include <time.h>
#include "game_results_recording.h"
#include "damage.h"
#include "game_results_record_and_updates.h"
#include "value_limits.h"

enum
{
	k_no_other_player = 0xff,
	k_holder_time_threshold_seconds = 3
};

// Gets the team of a player from the final results, or -1.
// @retail 0x196d20
long game_results_get_player_team(long player_slot)
{
	long team_index = NONE;
	if (g_game_results.final && player_slot != NONE && g_game_results_player_records.entries[player_slot].active)
		team_index = g_game_results_player_records.entries[player_slot].team_index;
	return team_index;
}

// Copies the model, colors and emblem of a player from the final results, or clears them.
// @retail 0x196d50
void game_results_get_player_appearance(long player_slot, s_game_results_appearance *appearance)
{
	if (g_game_results.final && player_slot != NONE && g_game_results_player_records.entries[player_slot].active)
	{
		*appearance = g_game_results_player_records.entries[player_slot].appearance;
		return;
	}
	memset(appearance, 0, sizeof(*appearance));
}

// Gets the player's adjusted skill level from the final results, or -1.
// This is the level at which matchmaking matched the player. It can be higher than hopper_skill_level,
// the player's own level in the matchmaking playlist (the hopper), to suit the highest level in the party.
// @retail 0x196da0
long game_results_get_player_level(long player_slot)
{
	long level = NONE;
	if (g_game_results.final && player_slot != NONE && g_game_results_player_records.entries[player_slot].active)
		level = g_game_results_player_records.entries[player_slot].adjusted_skill_level;
	return level;
}

// Adds to the player's kills (_versus_kills) or deaths (_versus_deaths) against this opponent within the
// statistic limits.
// @retail 0x196dd0
void game_results_add_versus_statistic(long player_slot, long statistic_index, long opponent_slot, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long counter_index = statistic_index +
			(player_slot * (long)k_results_slot_count + opponent_slot) * (long)k_results_pair_statistics;
		s_game_results_counter *counter = &(&g_game_results.counters.pairs[0][0][0])[counter_index];
		long minimum = g_game_results_statistic_table[(long)k_first_pair_range + statistic_index].minimum;
		long maximum = g_game_results_statistic_table[(long)k_first_pair_range + statistic_index].maximum;
		counter->value = PIN(counter->value + delta, minimum, maximum);
	}
}

// Adds to one of the player's counters for this damage category within the statistic limits.
// statistic_index is an e_game_category_statistic, from kills (0) through headshots (6).
// @retail 0x196e60
void game_results_add_category_statistic(long player_slot, long statistic_index, long damage_category, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long counter_index = player_slot * (long)k_results_player_stride + statistic_index
			+ damage_category * (long)s_game_results_snapshot::k_damage_counter_stride;
		s_game_results_counter *counter =
			&(&g_game_results.counters.player_counters[0][s_game_results_snapshot::k_damage_counter_offset])[counter_index];
		long minimum = g_game_results_statistic_table[(long)k_first_damage_range + statistic_index].minimum;
		long maximum = g_game_results_statistic_table[(long)k_first_damage_range + statistic_index].maximum;
		counter->value = PIN(counter->value + delta, minimum, maximum);
	}
}

// Turns a damage code into the category its statistics are kept under. The low six bits select the kind of
// damage. Kinds above 40 use the same category as kind zero.
// e_damage_reporting_kind (damage.h) names some of the kinds, including 4 (_damage_item_detonation).
// Projectiles and weapons take their kind from their tags. A melee strike takes it from the weapon's tag, or is
// _damage_melee_ordinary without a weapon.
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
	case _damage_fatal_fall:
		category = 1;
		break;
	case _damage_collision:
		category = 2;
		break;
	case _damage_melee_ordinary:
		category = 3;
		break;
	case _damage_item_detonation:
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
	case _damage_sniper_medal_first:
		category = 13;
		break;
	case _damage_sniper_medal_second:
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
	case _damage_melee_battery_drain:
		category = 22;
		break;
	case _damage_nonsticky_grenade:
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
	case _damage_bomb_blast:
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
	case _damage_flying_vehicle:
		category = 30;
		break;
	case _damage_skating_vehicle_30:
		category = 31;
		break;
	case _damage_vehicle_31:
		category = 32;
		break;
	case _damage_vehicle_32:
		category = 33;
		break;
	case _damage_skating_vehicle_33:
		category = 34;
		break;
	case 34:
		category = 35;
		break;
	case _damage_wheeled_vehicle:
		category = 36;
		break;
	case 36:
		category = 37;
		break;
	case _damage_skating_vehicle_37:
		category = 38;
		break;
	case _damage_differential_drive_vehicle:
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

// Adds to the player's count for one medal (e_game_medal), clamping the count to that medal's limits.
// Pass a medal index from 0 through 31.
// @retail 0x1970a0
void game_results_add_medal(long player_slot, long medal_index, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long counter_index = player_slot * (long)k_results_player_stride + medal_index;
		s_game_results_counter *counter =
			&(&g_game_results.counters.player_counters[0][s_game_results_snapshot::k_medal_counter_offset])[counter_index];
		long minimum = g_game_results_statistic_table[(long)k_first_medal_range + medal_index].minimum;
		long maximum = g_game_results_statistic_table[(long)k_first_medal_range + medal_index].maximum;
		counter->value = PIN(counter->value + delta, minimum, maximum);
	}
}

// Adds an event to the results, overwriting the oldest event when the buffer is full.
// The event is one s_result_event, copied as a block of dwords.
// @retail 0x197120
void game_results_append_event(const s_game_results_event_words *event)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		dword event_index = g_game_results.next_event_index;
		(*(s_game_results_event_words (*)[k_results_event_capacity])g_game_results.events)[event_index] = *event;
		g_game_results.next_event_index = (event_index + 1) % (long)k_results_event_capacity;
	}
}

/* The three event writers clear from &event.player_index to the end, leaving only the type byte.
   Taking the union member's address directly can change the stack layout. */

// Records a kill with the killer, victim, both positions, damage category and time.
// Stores player slots and passes full player indices to the position lookup, which uses only the slot bits.
// Skips the kill if either position is unavailable.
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

// Records a flag score with the carrier's position and the flag slot, including the neutral slot.
// Skips the event if the carrier's position is unavailable.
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

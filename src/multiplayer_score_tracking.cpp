// @flags /O2 /arch:SSE /Gr
/* Multiplayer scoring uses the victim's damage history to credit kills, assists and betrayals.
   Start at game_engine_score_unit_death. Player and team scores carry across rounds and replicate by row.
   This file also handles difficulty modifiers, loading progress and on-screen hints.
   Taking the address of an argument keeps its stack slot for later reads. */

#include "game_loop.h"
#include "game_time_and_random.h"
#include "player_lifecycle.h"
#include "sound_playback.h"
#include "hs_game_evaluators.h"
#include "ai_team_sides.h"
#include "object_kinds.h"
#include "hud_status.h"
#include "bitmap_sequences.h"
#include "view_context_storage.h"
#include "player_datum.h"
#include "unit_record.h"
#include "layout_checks.h"

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include <string.h>
#include <float.h>
#include <limits.h>
#include <wchar.h>
#include "interface_draw_inputs.h"
#include "x87_round.h"
#include "slot_handler.h"
#include "game_results_snapshot.h"
#include "game_results_object.h"
#include "game_engine_shared_rules.h"

#include "multiplayer_score_tracking.h"
#include "render_device.h"
#include "game_difficulty_table.h"
#include "simulation_entity_create.h"
#include "game_results_record_and_updates.h"
#include "game_results_recording.h"
#include "player_betrayal_limits.h"
#include "game_allegiances.h"
#include "game_engine_state_queries.h"
#include "game_engine_scoreboard.h"
#include "render_queue.h"
#include "interface_bitmap_quad.h"
#include "player_hint_state.h"
#include "shader_external_vector.h"
#include "new_hud_state_and_layouts.h"
#include "localized_string_tables.h"
#include "user_interface_text_parser.h"
#include "new_hud_player_style.h"
#include "text_layout.h"
#include "player_hints.h"

enum
{
	k_difficulty_modifier_count = 35,
	k_first_friendly_modifier = 4
};

// AI and damage calculations use the selected difficulty during a campaign and Normal elsewhere.
// @retail 0x1e9700
real game_get_campaign_modifier(short row)
{
	long difficulty = _game_difficulty_normal;

	if (g_current_game->game_type == _game_state_campaign)
		difficulty = g_current_game->difficulty;
	return game_lookup_difficulty_modifier(difficulty, row);
}

// The results table, damage categories and head-to-head counts have separate indices.
enum
{
	k_kills_counter = 7,
	k_assists_counter = 8,
	k_deaths_counter = 9,
	k_betrayals_counter = 10,
	k_suicides_counter = 11,
	k_longest_streak_counter = 12,
	_category_kills = 0,
	_category_deaths = 1,
	_category_betrayals = 2,
	_category_suicides = 3,
	_category_headshots = 6,
	k_damage_modifier_mask = 0xc0,
	k_headshot_modifier = 0x40,
	k_assist_capacity = k_unit_damage_source_count + 1
};

#define k_kill_chain_seconds 4.0f
#define k_kill_credit_seconds 6.0f
#define k_assist_damage_fraction 0.4f

// The same rows as s_statborg, indexed by column for replication and score changes.
struct s_statborg_columns
{
	long header;
	short players[k_variant_player_limit][k_player_score_columns];
	short teams[k_variant_team_limit][k_replicated_score_columns];
};
CHECK_SIZE(s_statborg_columns, sizeof(s_statborg));
CHECK_OFFSET(s_statborg_columns, players, offsetof(s_statborg, players));
CHECK_OFFSET(s_statborg_columns, teams, offsetof(s_statborg, teams));

// The game records the cause of death and ends both of the victim's streaks.
// A suicide takes precedence over a betrayal when both flags are set.
// @retail 0x1ea770
void game_engine_record_death(byte damage_code, long player_index, s_statborg *statistics,
	long killer_index, bool suicide, bool betrayal)
{
	long damage_category = game_results_category_from_damage_type(damage_code);
	// The statistics pointer and the killer's slot stay on the stack to match the original's code.
	s_statborg *const volatile *statistics_reference = &statistics;
	long volatile killer_slot = killer_index & 0xffff;
	long index = player_index & 0xffff;
	s_statborg *first_statistics = *statistics_reference;
	game_engine_add_player_statistic(player_index, k_deaths_counter, first_statistics, k_deaths_field, 1, true);
	game_results_add_category_statistic(index, _category_deaths, damage_category, 1);
	if (suicide)
	{
		game_engine_add_player_statistic(player_index, k_suicides_counter, statistics, k_suicides_field, 1, true);
		game_results_add_category_statistic(index, _category_suicides, damage_category, 1);
	}
	else if (betrayal && killer_index != NONE)
	{
		if (((s_player_datum *)g_player_records->data)[killer_slot].user_index != NONE)
			player_betrayal_record_kill(killer_index);
		game_engine_add_player_statistic(killer_index, k_betrayals_counter, statistics, k_betrayals_field, 1, true);
		game_results_add_category_statistic(killer_slot, _category_betrayals, damage_category, 1);
		game_engine_record_betrayer(player_index, killer_index);
	}
	statistics->players[index].kill_streak = 0;
	statistics->players[index].kill_chain = 0;
	statistics->players[index].last_kill_time = NONE;
	game_engine_multiplayer_state()->flags |= k_scores_changed;
}

// Credits the player with a kill and updates the kill streak and multiple-kill count.
// A streak can set both player and team records. chain_cutoff is the earliest qualifying tick for the previous kill.
// @retail 0x1ea5b0
void game_engine_record_kill(long player_index, s_statborg *statistics, long chain_cutoff, byte damage_code)
{
	long damage_category = game_results_category_from_damage_type(damage_code);
	long index = player_index & 0xffff;
	s_player_datum *player = ((s_player_datum *)g_player_records->data) + index;
	game_engine_add_player_statistic(player_index, k_kills_counter, statistics, k_kills_field, 1, true);
	game_results_add_category_statistic(index, _category_kills, damage_category, 1);
	if ((damage_code & k_damage_modifier_mask) == k_headshot_modifier)
		game_results_add_category_statistic(index, _category_headshots, damage_category, 1);

	// Save a new personal best within the limits of the results table.
	long previous_best = NONE;
	if (g_game_results.enabled)
	{
		long result = NONE;
		if (index != NONE)
			result = g_game_results.counters.groups[index][k_longest_streak_counter].value;
		previous_best = result;
	}
	++statistics->players[index].kill_streak;
	s_statborg_player_lookup *row = (s_statborg_player_lookup *)((byte *)statistics + index * (long)sizeof(s_statborg_player));
	short streak = row->player.kill_streak;
	if ((short)previous_best < streak)
	{
		long streak_length = streak;
		// A locked results table still supplies the previous best but cannot record a new one.
		if (g_game_results.enabled && !g_game_results.locked)
		{
			long minimum = g_game_results_statistic_table[k_longest_streak_counter].minimum;
			long maximum = g_game_results_statistic_table[k_longest_streak_counter].maximum;
			if (index != NONE)
			{
				s_game_results_counter *counter = &g_game_results.counters.groups[index][k_longest_streak_counter];
				counter->value = streak_length < minimum ? minimum : (streak_length > maximum ? maximum : streak_length);
			}
		}
	}

	// A team records its longest individual streak.
	if (game_engine_is_team_variant() && player->team != NONE)
	{
		long team = player->team;
		long team_maximum = NONE;
		if (g_game_results.enabled)
		{
			long result = NONE;
			if (team != NONE)
				result = g_game_results.counters.counters[team][k_longest_streak_counter].value;
			team_maximum = result;
		}
		if ((short)team_maximum < row->player.kill_streak)
			game_results_set_statistic(NONE, team, k_longest_streak_counter, row->player.kill_streak);
	}

	// Keep the byte offsets because field access changes the generated code. The player starts
	// four bytes into row, so last_kill_time is at 0x1c and kill_chain at 0x18.
	if (*(long *)((byte *)row + 0x1c) >= chain_cutoff)
		++*(short *)((byte *)row + 0x18);
	else
		*(short *)((byte *)row + 0x18) = 1;
	row->player.last_kill_time = g_game_time_globals->game_time;
	game_engine_multiplayer_state()->flags |= k_scores_changed;
}

void game_results_record_kill(long player_index, long victim_index, byte damage_code);

void game_results_add_versus_statistic(long player_index, long statistic_index, long opponent_index, long delta);
void game_engine_record_betrayal_assist(long victim_index, long player_index, s_statborg_columns *table);

static inline bool player_list_contains(long const *players, long count, long player_index)
{
	for (long i = 0; i < count; ++i)
		if (player_index == players[i])
			return true;
	return false;
}

/* Scores a unit's death, credits kills and assists, records betrayals and sets the victim's respawn delay.
   A reported enemy has sole claim to the kill. Otherwise the largest qualifying damage total among
   the reported player and recent enemy attackers wins, with the reported player as the fallback. */
// @retail 0x1e9fa0
void __stdcall game_engine_score_unit_death(void *score_table, long object_index, long reported_player,
	word reported_team, byte reported_damage_code)
{
	if (!*(byte *)&((s_statborg *)score_table)->valid)
		return;
	s_statborg *statistics = (s_statborg *)score_table;
	long victim = unit_get_player_index(object_index);
	long victim_team = NONE;
	long killer_team = NONE;
	long killer = NONE;
	byte damage_code = reported_damage_code;
	if (victim != NONE)
		victim_team = ((s_player_datum *)g_player_records->data)[victim & 0xffff].team;
	long chain_cutoff = game_time_clock_tick_count() -
		real_to_long((real)g_game_time_globals->ticks_per_second * k_kill_chain_seconds);
	long credit_cutoff = game_time_clock_tick_count() -
		real_to_long((real)g_game_time_globals->ticks_per_second * k_kill_credit_seconds);
	s_unit_record *unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);

	// An enemy named in the report has exclusive claim to the kill.
	short reported_slot = NONE;
	bool consider_other_attackers = true;
	if (reported_player != NONE && game_is_team_hostile((short)victim_team, (short)reported_team))
		consider_other_attackers = false;
	short credited_slot = NONE;
	real most_damage = -FLT_MAX;
	s_unit_damage_source *record;
	short i;

	// The time is that of the last hit. The amount includes earlier hits in the same record, even those before the
	// cutoff. Both passes walk the history with the same pointer to match the original code.
	for (i = 0, record = unit->damage_sources; i < k_unit_damage_source_count; ++i, ++record)
	{
		long player_index = record->player_index;
		if (player_index == NONE)
			continue;
		if (player_index == reported_player)
			reported_slot = i;
		else
		{
			if (!consider_other_attackers)
				continue;
			s_player_datum *player = (s_player_datum *)record_pool_lookup(g_player_records, player_index);
			if (!player || !game_is_team_hostile((short)victim_team, player->team))
				continue;
		}
		// The unsigned cutoff excludes all normal hit times during the first six seconds.
		if (*(dword *)&record->time > (dword)credit_cutoff && record->amount > most_damage)
		{
			credited_slot = i;
			most_damage = record->amount;
		}
	}

	// Only a valid damage source can set the threshold for assists.
	if (credited_slot == NONE)
		credited_slot = reported_slot;
	bool kill_uncredited = false;
	real assist_threshold = 0.0f;
	long assist_count = 0;
	long betrayal_assist_count = 0;
	if (credited_slot != NONE)
	{
		s_unit_damage_source const *selected_record = &unit->damage_sources[credited_slot];
		damage_code = unit->damage_codes[credited_slot];
		if (datum_get_inlined(g_player_records, selected_record->player_index))
		{
			killer = selected_record->player_index;
			assist_threshold = selected_record->amount * k_assist_damage_fraction;
		}
	}
	// When the report and the history agree on the killer, the reported damage code takes priority.
	if (killer != NONE && killer == reported_player)
		damage_code = reported_damage_code;
	if (killer == NONE && datum_get_inlined(g_player_records, reported_player))
	{
		killer = reported_player;
		damage_code = reported_damage_code;
	}

	// Award a kill only for an enemy player.
	if (killer != NONE)
	{
		s_player_datum *player = (s_player_datum *)(g_player_records->data + (killer & 0xffff) * (long)sizeof(s_player_datum));
		killer_team = player->team;
		if (game_is_team_hostile((short)victim_team, player->team) && victim != NONE)
		{
			game_results_record_kill(killer, victim, damage_code);
			game_engine_record_kill(killer, statistics, chain_cutoff, damage_code);
		}
		else
		{
			++player->uncredited_kills;
			kill_uncredited = true;
		}
	}

	long assists[k_assist_capacity];
	long betrayal_assists[k_assist_capacity];
	// Assists use all four records without another time check. A player other than the killer
	// must exceed 40% of the credited damage unless the report names that player.
	if (assist_threshold > 0.0f && victim != NONE)
	{
		record = unit->damage_sources;
		for (long i = 0; i < k_unit_damage_source_count; ++i)
		{
			s_player_datum *player = (s_player_datum *)datum_get_inlined(g_player_records, record->player_index);
			if (player && record->player_index != killer &&
				(record->player_index == reported_player || record->amount > assist_threshold))
			{
				if (game_is_team_hostile((short)victim_team, player->team))
					assists[assist_count++] = record->player_index;
				else
					betrayal_assists[betrayal_assist_count++] = record->player_index;
			}
			++record;
		}
	}

	// A passenger's kill can also earn the driver an assist even if the driver dealt no damage.
	if (killer != NONE && victim != NONE)
	{
		s_player_datum *player = (s_player_datum *)(g_player_records->data + (killer & 0xffff) * (long)sizeof(s_player_datum));
		if (game_is_team_hostile((short)victim_team, player->team))
		{
			long killer_unit = player->unit_index;
			if (killer_unit != NONE)
			{
				long root = object_get_root(killer_unit);
				if ((1 << object_header_get(root)->type) & k_object_unit_mask)
				{
					s_unit_record *root_unit = (s_unit_record *)object_get(root);
					if (root_unit->driver_index != NONE && root_unit->driver_index != killer_unit)
					{
						s_unit_record *driver = (s_unit_record *)object_get(root_unit->driver_index);
						if (driver->controlling_player != NONE)
						{
							s_player_datum *driver_player = (s_player_datum *)(g_player_records->data +
								(driver->controlling_player & 0xffff) * (long)sizeof(s_player_datum));
							if (game_is_team_hostile((short)victim_team, driver_player->team) && (dword)assist_count < k_assist_capacity)
								assists[assist_count++] = driver->controlling_player;
						}
					}
				}
			}
		}
	}
	if (victim != NONE)
	{
		// Check for a spree-ending announcement before the death clears the victim's streak.
		game_engine_player_death(killer, victim, kill_uncredited, damage_code);
		if (killer != NONE)
		{
			long killer_slot = killer & 0xffff;
			long victim_slot = victim & 0xffff;
			game_results_add_versus_statistic(killer_slot, _versus_kills, victim_slot, 1);
			game_results_add_versus_statistic(victim_slot, _versus_deaths, killer_slot, 1);
		}
	}

	// The driver may already have dealt damage. Credit each player only once.
	for (long i = 0; i < assist_count; ++i)
	{
		if (!player_list_contains(assists, i, assists[i]))
		{
			game_engine_add_player_statistic(assists[i], k_assists_counter, statistics, k_assists_field, 1, true);
			game_engine_multiplayer_state()->flags |= k_scores_changed;
		}
	}
	for (long i = 0; i < betrayal_assist_count; ++i)
	{
		if (!player_list_contains(betrayal_assists, i, betrayal_assists[i]))
			game_engine_record_betrayal_assist(victim, betrayal_assists[i], (s_statborg_columns *)statistics);
	}
	if (victim != NONE)
	{
		// A suicide follows the report even when the damage history gives another player the kill.
		bool suicide = reported_player == victim;
		bool betrayal = false;
		if (game_engine_is_team_game() && victim_team != NONE && killer_team != NONE && victim_team == killer_team)
			betrayal = true;
		game_engine_record_death(damage_code, victim, statistics, killer, suicide, betrayal);
	}
}

// The game adds delta as a signed short and keeps the statistic within the score limits.
// A counter of NONE skips the game results.
// Team variants can apply the same change to the player's team.
// @retail 0x1e9ce0
void game_engine_add_player_statistic(long player_index, long counter, s_statborg *statistics,
	long column, long delta, bool by_team)
{
	long index = player_index & 0xffff;
	((s_statborg_columns *)statistics)->players[index][column] = (short)CLAMP_TO_RANGE(
		((s_statborg_columns *)statistics)->players[index][column] + (short)delta, -k_statistic_limit, k_statistic_limit);
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
	if (counter != NONE)
		game_results_set_statistic(index, NONE, counter, ((s_statborg_columns *)statistics)->players[index][column]);
	if (by_team && game_engine_is_team_variant())
	{
		s_player_datum *player = (s_player_datum *)datum_get_absolute_inlined(g_player_records, index);
		if (player && player->team != NONE)
			game_engine_add_team_statistic(player->team, statistics, column, counter, delta);
	}
}

// Clearing one field marks the entire row for replication.
// @retail 0x1e9c90
void game_engine_clear_player_statistic(long player_index, long column, s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	long index = player_index & 0xffff;
	(*table_reference)->players[index][column] = 0;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
}

// A full reset also clears the streaks and last kill time outside the replicated part of the row.
// @retail 0x1e9f40
void game_engine_reset_player_statistics(long player_index, s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	long index = player_index & 0xffff;
	memset((*table_reference)->players[index], 0, sizeof(table->players[index]));
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
}

// Round scores carry into the totals and player streaks start over. During the finish
// countdown the last round's scores stay in the table.
// @retail 0x1e97b0
void game_engine_accumulate_round_scores(s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		short *row = (*table_reference)->players[i];
		row[k_kill_streak_field] = 0;
		*(long *)&row[k_last_kill_time_field] = 0;
		row[k_kill_chain_field] = 0;
		if (row[k_round_score_field] != 0)
		{
			row[k_total_score_field] += row[k_round_score_field];
			if (!g_current_game->finish_countdown_started)
				row[k_round_score_field] = 0;
			if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
				simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << i);
		}
	}
	long team = 0;
	do
	{
		short *row = (*table_reference)->teams[team];
		if (row[k_round_score_field] != 0)
		{
			row[k_total_score_field] += row[k_round_score_field];
			if (!g_current_game->finish_countdown_started)
				row[k_round_score_field] = 0;
			if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
				simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << (team + k_variant_player_limit));
		}
		team++;
	} while (team < k_variant_team_limit);
}

// s_statborg_data in game_engine_entity_definitions.cpp sends nine columns per row.
// Keep the two-dimensional arrays here to match the original's code when applying scores.
struct s_score_update_packet
{
	short players[k_variant_player_limit][k_replicated_score_columns];
	short teams[k_variant_team_limit][k_replicated_score_columns];
};
CHECK_SIZE(s_score_update_packet, 0x1b0);

// Copy the changed columns and tell the caller whether it can omit this row.
PRIVATE __forceinline bool update_player_score_row(short *destination, const short *source)
{
	bool same = true;
	if (destination[k_round_score_field] != source[k_round_score_field])
	{
		destination[k_round_score_field] = source[k_round_score_field];
		same = false;
	}
	if (destination[k_total_score_field] != source[k_total_score_field])
	{
		destination[k_total_score_field] = source[k_total_score_field];
		same = false;
	}
	if (destination[k_kills_field] != source[k_kills_field])
	{
		destination[k_kills_field] = source[k_kills_field];
		same = false;
	}
	if (destination[k_deaths_field] != source[k_deaths_field])
	{
		destination[k_deaths_field] = source[k_deaths_field];
		same = false;
	}
	if (destination[k_suicides_field] != source[k_suicides_field])
	{
		destination[k_suicides_field] = source[k_suicides_field];
		same = false;
	}
	if (destination[k_betrayals_field] != source[k_betrayals_field])
	{
		destination[k_betrayals_field] = source[k_betrayals_field];
		same = false;
	}
	if (destination[k_assists_field] != source[k_assists_field])
	{
		destination[k_assists_field] = source[k_assists_field];
		same = false;
	}
	if (destination[k_rounds_won_field] != source[k_rounds_won_field])
	{
		destination[k_rounds_won_field] = source[k_rounds_won_field];
		same = false;
	}
	if (destination[k_betrayal_assists_field] != source[k_betrayal_assists_field])
	{
		destination[k_betrayal_assists_field] = source[k_betrayal_assists_field];
		same = false;
	}
	return same;
}

// Bits 0 through 15 select players and bits 16 through 23 select teams. On return the mask
// identifies only the rows that changed in the packet.
// @retail 0x1e98e0
void __stdcall game_engine_build_statistics_update(void *statistics_state, long mask_address, void *packet_data)
{
	void *const *state_reference = &statistics_state;
	const long *mask_reference = &mask_address;
	void *const *packet_reference = &packet_data;
	s_statborg_columns *table = (s_statborg_columns *)*state_reference;
	s_score_update_packet *packet = (s_score_update_packet *)*packet_reference;
	dword *mask = (dword *)*mask_reference;
	dword changed = 0;

	// Drop player rows whose replicated columns are unchanged.
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		dword selected = 1u << i;
		if (selected & *mask)
		{
			if (!update_player_score_row(packet->players[i], table->players[i]))
				changed |= selected;
			else
				changed &= ~selected;
		}
	}

	// Keep the two pointer bases for the compiler. The round score is two columns before kills
	// in the source and eight columns before betrayal assists in the destination.
	short const *source = table->teams[0] + k_kills_field;
	for (long team = 0; team < k_variant_team_limit; source += k_replicated_score_columns, team++)
	{
		if (*mask & (1 << (team + k_variant_player_limit)))
		{
			short *destination = packet->teams[team] + k_betrayal_assists_field;
			bool same = true;
			// Team scores and combat totals share one row.
			if (destination[-8] != source[-2])
			{
				destination[-8] = source[-2];
				same = false;
			}
			if (destination[-7] != source[-1])
			{
				destination[-7] = source[-1];
				same = false;
			}
			if (destination[-6] != source[0])
			{
				destination[-6] = source[0];
				same = false;
			}
			if (destination[-5] != source[1])
			{
				destination[-5] = source[1];
				same = false;
			}
			if (destination[-4] != source[2])
			{
				destination[-4] = source[2];
				same = false;
			}
			if (destination[-3] != source[3])
			{
				destination[-3] = source[3];
				same = false;
			}
			if (destination[-2] != source[4])
			{
				destination[-2] = source[4];
				same = false;
			}
			if (destination[-1] != source[5])
			{
				destination[-1] = source[5];
				same = false;
			}
			if (destination[0] != source[6])
			{
				destination[0] = source[6];
				same = false;
			}
			// A change in any column marks the whole team row.
			if (!same)
				changed |= 1 << (team + k_variant_player_limit);
			else
				changed &= ~(1 << (team + k_variant_player_limit));
		}
	}
	*mask = changed;
}

// When a local player's betrayal or betrayal assist count rises, the game reports each
// incident separately, even if several arrive in one update.
// @retail 0x1e9ad0
bool __stdcall game_engine_apply_statistics_update(void *statistics_state, long mask, void *packet_data)
{
	s_statborg_columns *table = (s_statborg_columns *)statistics_state;
	s_score_update_packet *packet = (s_score_update_packet *)packet_data;
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		short *row = table->players[i];
		if (mask & (1 << i))
		{
			for (long column = 0; column < k_replicated_score_columns; column++)
			{
				if (column == k_betrayals_field || column == k_betrayal_assists_field)
				{
					// The previous count tells how many incidents are new.
					long count = packet->players[i][column] - row[column];
					if (count > 0)
					{
						long player_index = NONE;
						if (datum_get_absolute_inlined(g_player_records, i))
							player_index = data_datum_index(g_player_records, i);
						if (player_index != NONE)
						{
							s_player_datum *player = NULL;
							long index = player_index & 0xffff;
							if (index < g_player_records->high_water_index)
							{
								s_player_datum *entry = (s_player_datum *)(g_player_records->data + index * g_player_records->size);
								if (entry->identifier && entry->identifier == player_index >> 16)
									player = entry;
							}
							if (player && player->user_index != NONE)
							{
								do
								{
									if (column == k_betrayal_assists_field)
										player_betrayal_record_assist(player_index);
									else
										player_betrayal_record_kill(player_index);
								} while (--count);
							}
						}
					}
				}
				row[column] = packet->players[i][column];
			}
		}
	}
	// Team totals change without reporting the same betrayals again.
	for (long team = 0; team < k_variant_team_limit; team++)
	{
		if (mask & (1 << (team + k_variant_player_limit)))
		{
			short *destination = &table->teams[team][0];
			for (long column = 0; column < k_replicated_score_columns; column++)
				destination[column] = packet->teams[team][column];
		}
	}
	return true;
}

enum { k_loading_text_capacity = 0x100 };

typedef void (__stdcall *text_callback)(const char *text, long context);

struct s_text_callback_state
{
	text_callback begin;
	text_callback field_4;
	text_callback end;
	long context;
	text_callback override_begin;
	text_callback field_14;
	text_callback override_end;
	long override_context;
	bool disabled;
	bool pending;
	char text[k_loading_text_capacity];
	long index;
	long value;
};

s_text_callback_state g_loading_progress_state;

// The override callback takes precedence. Disabling callbacks still ends the pending stage.
// @retail 0x1e9650
void loading_progress_end()
{
	if (g_loading_progress_state.pending)
	{
		if (!g_loading_progress_state.disabled)
		{
			if (g_loading_progress_state.override_end)
				g_loading_progress_state.override_end(g_loading_progress_state.text, g_loading_progress_state.override_context);
			else if (g_loading_progress_state.end)
				g_loading_progress_state.end(g_loading_progress_state.text, g_loading_progress_state.context);
		}
		g_loading_progress_state.pending = false;
	}
}

// The previous stage ends before its text changes. The new stage starts with up to 255
// characters of status text and uses the override callback when one is set.
// @retail 0x1e95d0
void __stdcall loading_progress_begin(const char *text)
{
	const char *const *text_reference = &text;
	loading_progress_end();
	g_loading_progress_state.pending = true;
	strncpy(g_loading_progress_state.text, *text_reference, sizeof(g_loading_progress_state.text));
	g_loading_progress_state.text[(long)sizeof(g_loading_progress_state.text) - 1] = 0;
	g_loading_progress_state.index = NONE;
	g_loading_progress_state.value = 0;
	if (!g_loading_progress_state.disabled)
	{
		if (g_loading_progress_state.override_begin)
			g_loading_progress_state.override_begin(g_loading_progress_state.text, g_loading_progress_state.override_context);
		else if (g_loading_progress_state.begin)
			g_loading_progress_state.begin(g_loading_progress_state.text, g_loading_progress_state.context);
	}
}

// Swapping two players marks both rows for replication. A distributed client in mode 4
// leaves the swap to the host.
// @retail 0x1e9e80
void game_engine_swap_player_statistics(long first_slot, s_statborg_columns *table, long second_slot)
{
	long const *second_reference = &second_slot;
	short temporary[k_player_score_columns];
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		memcpy(temporary, table->players[first_slot], sizeof(temporary));
		memcpy(table->players[first_slot], table->players[*second_reference], sizeof(temporary));
		memcpy(table->players[*second_reference], temporary, sizeof(temporary));
		if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
			simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << first_slot);
		if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
			simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << *second_reference);
	}
}

/* Each entry gives the alternate row for a friendly team. A value of -1 means there is none. */
const unsigned short g_game_friendly_modifier_table[k_difficulty_modifier_count] =
{
	k_first_friendly_modifier, k_first_friendly_modifier + 1, k_first_friendly_modifier + 2, k_first_friendly_modifier + 3,
	-1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1
};

// Friendly teams in the campaign use their alternate row at the selected difficulty.
// Without an alternate they use the original row at Normal difficulty.
// @retail 0x1e9720
real game_get_allegiance_modifier(short row, short team)
{
	short difficulty;
	if (g_current_game->game_type == _game_state_campaign)
		difficulty = g_current_game->difficulty;
	else
		difficulty = _game_difficulty_normal;
	if (g_current_game->game_type == _game_state_multiplayer)
	{
		difficulty = _game_difficulty_normal;
	}
	else if (g_current_game->game_type == _game_state_campaign && !team_is_enemy(k_ai_player_team, team))
	{
		// Both row indices stay 16 bits wide to match the original code.
		short alternate = g_game_friendly_modifier_table[(short)row];
		if ((short)alternate == NONE)
			difficulty = _game_difficulty_normal;
		else
			row = alternate;
	}
	return game_lookup_difficulty_modifier(difficulty, (short)row);
}

// Counts a betrayal assist and records the assisting player as a betrayer.
// The victim's prompt names the first betrayer recorded. An assist can fill that slot before the death is recorded.
// @retail 0x1ea880
void game_engine_record_betrayal_assist(long victim_index, long player_index, s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	if (player_index != NONE && victim_index != player_index)
	{
		long index = player_index & 0xffff;
		if (((s_player_datum *)g_player_records->data)[index].user_index != NONE)
			player_betrayal_record_assist(player_index);
		game_engine_record_betrayer(victim_index, player_index);
		short *entry = &(*table_reference)->players[index][k_betrayal_assists_field];
		long total = *entry + 1;
		if (total < -k_statistic_limit)
			total = -k_statistic_limit;
		else if (total > k_statistic_limit)
			total = k_statistic_limit;
		*entry = (short)total;
		if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
			simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
	}
}

void player_hint_build_quad(short_rectangle2d const *bounds, point2f *points, long first_corner);

enum
{
	k_first_alternate_style_model = 1,
	k_second_alternate_style_model = 3,
	k_hint_panel_inset = 8,
	k_hint_edge_width = 10,
	k_hint_quad_points = 4,
	k_hint_full_screen_font = 6,
	k_hint_split_screen_font = 5,
	k_hint_center_alignment = 2,
	k_hint_horizontal_padding = 5,
	k_hint_vertical_padding = 1,
	_hint_active = 2,
	_hint_grace_period = 3
};

// Draws the hint panel in the local player's HUD style and tells the caller whether to draw the text.
// An unset shader or bitmap allows text alone. If a configured texture is unavailable, the caller skips the text too.
// @retail 0x1e9140
bool __stdcall player_hint_draw_background(short_rectangle2d const *bounds)
{
	s_hud_globals_definition *definition = g_hud_tag_settings;
	long shader_index = definition->hint_shader_index;
	// Keep the byte base so the compiler selects offsets before loading the four tag indices.
	byte *bitmaps = (byte *)definition;
	bool result = true;
	long diagonal, corner, edge, center;
	bool alternate = false;

	// Choose the texture set for this view.
	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];
		if (player_index != NONE)
		{
			s_player_datum *player = (s_player_datum *)(g_player_records->data + (player_index & 0xffff) * (long)sizeof(s_player_datum));
			alternate = *(byte *)&player->settings.representation_index == k_first_alternate_style_model ||
				*(byte *)&player->settings.representation_index == k_second_alternate_style_model;
		}
	}
	if (alternate)
	{
		corner = *(long *)(bitmaps + (long)offsetof(s_hud_globals_definition, alternate_hint_panel.corner.tag_index));
		diagonal = *(long *)(bitmaps + (long)offsetof(s_hud_globals_definition, alternate_hint_panel.diagonal.tag_index));
		edge = *(long *)(bitmaps + (long)offsetof(s_hud_globals_definition, alternate_hint_panel.edge.tag_index));
		center = *(long *)(bitmaps + (long)offsetof(s_hud_globals_definition, alternate_hint_panel.center.tag_index));
	}
	else
	{
		corner = *(long *)(bitmaps + (long)offsetof(s_hud_globals_definition, hint_panel.corner.tag_index));
		diagonal = *(long *)(bitmaps + (long)offsetof(s_hud_globals_definition, hint_panel.diagonal.tag_index));
		edge = *(long *)(bitmaps + (long)offsetof(s_hud_globals_definition, hint_panel.edge.tag_index));
		center = *(long *)(bitmaps + (long)offsetof(s_hud_globals_definition, hint_panel.center.tag_index));
	}

	// Request all four textures before drawing any part of the panel.
	if (shader_index != NONE && corner != NONE && diagonal != NONE && edge != NONE && center != NONE)
	{
		s_bitmap_data *corner_bitmap = (s_bitmap_data *)((s_bitmap_tag *)g_tag_instances[corner & 0xffff].bytes)->bitmaps;
		s_bitmap_data *diagonal_bitmap = (s_bitmap_data *)((s_bitmap_tag *)g_tag_instances[diagonal & 0xffff].bytes)->bitmaps;
		s_bitmap_data *edge_bitmap = (s_bitmap_data *)((s_bitmap_tag *)g_tag_instances[edge & 0xffff].bytes)->bitmaps;
		s_bitmap_data *center_bitmap = (s_bitmap_data *)((s_bitmap_tag *)g_tag_instances[center & 0xffff].bytes)->bitmaps;
		if (!bitmap_predict_texture(corner_bitmap))
			result = false;
		if (!bitmap_predict_texture(diagonal_bitmap))
			result = false;
		if (!bitmap_predict_texture(edge_bitmap))
			result = false;
		if (!bitmap_predict_texture(center_bitmap))
			result = false;
		if (result)
		{
			// Inset the text bounds and translate them into screen coordinates.
			short_rectangle2d inner;
			inner.left = bounds->left + k_hint_panel_inset;
			inner.top = bounds->top + k_hint_panel_inset;
			inner.right = bounds->right - k_hint_panel_inset;
			inner.bottom = bounds->bottom - k_hint_panel_inset;
			inner.left += g_render_view_storage.camera.left;
			inner.right += g_render_view_storage.camera.left;
			inner.bottom += g_render_view_storage.camera.top;
			inner.top += g_render_view_storage.camera.top;

			// Fill the center with the whole texture.
			short_rectangle2d piece = inner;
			real coordinates[4];
			coordinates[0] = 0.0f;
			coordinates[1] = 1.0f;
			coordinates[2] = 0.0f;
			coordinates[3] = 1.0f;
			point2f points[k_hint_quad_points];
			player_hint_build_quad(&piece, points, 0);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, center, 0, shader_index);

			// Rotate the edge texture for each side.
			short top = inner.top - k_hint_edge_width;
			piece.top = top;
			piece.left = inner.left;
			piece.right = inner.right;
			piece.bottom = inner.top;
			player_hint_build_quad(&piece, points, 0);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, edge, 0, shader_index);
			piece.top = inner.bottom;
			short bottom = inner.bottom + k_hint_edge_width;
			piece.bottom = bottom;
			piece.left = inner.left;
			piece.right = inner.right;
			player_hint_build_quad(&piece, points, 2);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, edge, 0, shader_index);
			short left = inner.left - k_hint_edge_width;
			piece.left = left;
			piece.bottom = inner.bottom;
			piece.top = inner.top;
			piece.right = inner.left;
			player_hint_build_quad(&piece, points, 1);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, edge, 0, shader_index);
			short right = inner.right + k_hint_edge_width;
			piece.right = right;
			piece.bottom = inner.bottom;
			piece.left = inner.right;
			piece.top = inner.top;
			player_hint_build_quad(&piece, points, 3);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, edge, 0, shader_index);

			// Opposite corners share a texture, rotated half a turn.
			piece.left = left;
			piece.top = top;
			piece.right = inner.left;
			piece.bottom = inner.top;
			player_hint_build_quad(&piece, points, 0);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, corner, 0, shader_index);
			piece.top = inner.bottom;
			piece.right = right;
			piece.bottom = bottom;
			piece.left = inner.right;
			player_hint_build_quad(&piece, points, 2);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, corner, 0, shader_index);
			piece.left = inner.right;
			piece.top = top;
			piece.right = right;
			piece.bottom = inner.top;
			player_hint_build_quad(&piece, points, 0);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, diagonal, 0, shader_index);
			piece.left = left;
			piece.top = inner.bottom;
			piece.bottom = bottom;
			piece.right = inner.left;
			player_hint_build_quad(&piece, points, 2);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, diagonal, 0, shader_index);
		}
	}
	return result;
}

// Adds delta to a team statistic and marks the team's row for replication. Player and team statistics share limits.
// The optional results counter applies its own limits to the new total when results are enabled and unlocked.
// @retail 0x1e9df0
void game_engine_add_team_statistic(long team, s_statborg *statistics, long column, long counter, short volatile delta)
{
	short *entry = &((s_statborg_columns *)statistics)->teams[team][column];
	long total = *entry + delta;
	if (total < -k_statistic_limit)
		total = -k_statistic_limit;
	else if (total > k_statistic_limit)
		total = k_statistic_limit;
	*entry = (short)total;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << (team + k_variant_player_limit));
	if (counter != NONE)
		game_results_set_statistic(NONE, team, counter, *entry);
}

extern long g_render_player_view_count;

/* Text outside the four local player views stays fully opaque. */
PRIVATE inline real player_hint_get_view_alpha(long index)
{
	real result;
	if (index >= 0 && index < k_hud_user_count)
		result = g_interface_draw_inputs.user_values[index];
	else
		result = 1.0f;
	return result;
}

// The center of the player's view holds one message. A betrayal prompt takes priority over
// a scripted message, which in turn takes priority over the active hint.
// @retail 0x1e6fe0
void player_hint_draw(long local_player_index)
{
	s_player_hint_globals *globals = g_player_hint_globals;
	if (!globals->hints_enabled)
		return;
	word text[k_engine_text_capacity];
	word temporary[k_engine_text_capacity];
	text[0] = 0;
	bool show_betrayal_prompt = false;

	// Try the betrayal prompt first so the name substitution uses the right player.
	if (local_player_index != NONE)
	{
		long player_index = g_local_player_assignments->entries[local_player_index];
		long betrayer_player_index;
		if (player_index != NONE && game_engine_has_betrayal_prompt(player_index, &betrayer_player_index))
		{
			// The prompt uses this HUD slot for the betrayer's name until text substitution finishes.
			((s_new_hud_globals *)g_new_hud_state)->betrayer_player_index = betrayer_player_index;
			temporary[0] = 0;
			if (player_can_boot_betrayer(player_index))
				hud_get_message_text(g_hud_tag_settings->boot_betrayer_prompt, temporary);
			else
				hud_get_message_text(g_hud_tag_settings->betrayal_message, temporary);
			wcsncpy((wchar_t *)text, (wchar_t const *)temporary, k_engine_text_capacity - 1);
			text[k_engine_text_capacity - 1] = 0;
			parse_text_substitutions(text, k_engine_text_capacity);
			((s_new_hud_globals *)g_new_hud_state)->betrayer_player_index = NONE;
			show_betrayal_prompt = true;
		}
	}

	// A scripted message bypasses the hint's display limit while its timer keeps running.
	if (!show_betrayal_prompt)
	{
		long string_handle;
		if (globals->is_hint_overridden && globals->scripted_hint_string_id != 0 && globals->scripted_hint_string_id != NONE)
			string_handle = globals->scripted_hint_string_id;
		else
		{
			s_player_hint_state *players = globals->players;
			long index = players[local_player_index].current_hint_index;
			s_player_hint_state *state = &players[local_player_index];
			if (index == NONE)
				return;
			s_player_hint_transition *transition = &players[local_player_index].transitions[index];
			if (transition->state != _hint_active && transition->state != _hint_grace_period)
				return;
			s_player_hint_definition *entry = player_hint_get_definition(index);
			if (!entry)
				return;
			// The display limit is in seconds. Zero leaves the hint visible for its entire active period.
			word delay = entry->display_limit_seconds;
			if (delay && g_game_time_globals->ticks_per_second * delay <= state->elapsed_ticks)
				return;
			string_handle = player_hint_get_string_id(state->current_hint_index);
		}
		temporary[0] = 0;
		if (g_hud_tag_settings && g_hud_tag_settings->string_list != NONE)
			localized_text_copy(g_hud_tag_settings->string_list, string_handle, temporary);
		wcsncpy((wchar_t *)text, (wchar_t const *)temporary, k_engine_text_capacity - 1);
		text[k_engine_text_capacity - 1] = 0;
		parse_text_substitutions(text, k_engine_text_capacity);
	}
	if (!text[0])
		return;

	// Choose the font for the view size and the color for the HUD style.
	color4f default_color = *(color4f const *)g_color_argb_black;
	long font = g_render_player_view_count <= 1 ? k_hint_full_screen_font : k_hint_split_screen_font;
	color4f color;
	bool alternate = new_hud_is_alternate_style(g_render_view_storage.view_context.local_user);
	if (alternate)
	{
		color.alpha = player_hint_get_view_alpha(g_render_view_storage.view_context.local_user);
		color.red = 0.9647058844566345f;
		color.green = 0.8627451062202454f;
	}
	else
	{
		color.alpha = player_hint_get_view_alpha(g_render_view_storage.view_context.local_user);
		color.red = 0.7137255072593689f;
		color.green = 0.8588235378265381f;
	}
	color.blue = 1.0f;
	default_color.alpha = player_hint_get_view_alpha(g_render_view_storage.view_context.local_user);
	text_set_style(font, NONE, k_hint_center_alignment, 0, &color, &default_color);
	text_set_color(&color);

	// Measure without clipping, then center the padded text within this view.
	short_rectangle2d limits;
	limits.left = SHRT_MIN;
	limits.top = SHRT_MIN;
	limits.right = SHRT_MAX;
	limits.bottom = SHRT_MAX;
	short_rectangle2d bounds, measured;
	text_measure_string(text, &limits, &bounds, &measured, 1.0f);
	long center_x = (g_render_view_storage.camera.safe_area.left + g_render_view_storage.camera.safe_area.right) / 2 -
		g_render_view_storage.camera.left;
	long center_y = (g_render_view_storage.camera.safe_area.top + g_render_view_storage.camera.safe_area.bottom) / 2 -
		g_render_view_storage.camera.top;
	long half_width = (short)(bounds.right - bounds.left) / 2 + k_hint_horizontal_padding;
	long half_height = (short)(bounds.bottom - bounds.top) / 2 + k_hint_vertical_padding;
	limits.left = (short)(center_x - half_width);
	limits.top = (short)(center_y - half_height);
	limits.right = (short)(center_x + half_width);
	limits.bottom = (short)(center_y + half_height);

	// Wait for the panel textures before showing the message.
	if (player_hint_draw_background((short_rectangle2d const *)&limits))
		text_draw_string(&limits, (word const *)text, NULL, NULL, 0, 1.0f, 0, NULL);
}

/* Builds a rectangle for a piece of the hint panel. first_corner selects where the top left corner
   falls in the clockwise sequence of points, rotating the texture in quarter turns.
   The point pointers match the original's code. */
// @retail 0x1e90b0
void player_hint_build_quad(const short_rectangle2d *bounds, point2f *points, long first_corner)
{
	real left = (real)bounds->left;
	real right = (real)bounds->right;
	real top = (real)bounds->top;
	real bottom = (real)bounds->bottom;
	point2f *point = &points[first_corner % k_hint_quad_points];
	point->x = left;
	point->y = top;
	point = &points[(first_corner + 1) % k_hint_quad_points];
	point->x = right;
	point->y = top;
	point = &points[(first_corner + 2) % k_hint_quad_points];
	point->x = right;
	point->y = bottom;
	point = &points[(first_corner + 3) % k_hint_quad_points];
	point->x = left;
	point->y = bottom;
}

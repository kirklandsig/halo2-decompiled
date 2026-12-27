// @flags /O2 /arch:SSE /Gr
/* Multiplayer scoring uses the victim's damage history to credit kills, assists and betrayals.
   Start at game_engine_score_unit_death. The scores stand in one table, s_statborg, with a row for each player
   and each team. A kill streak ends at death or at the end of a round. A kill chain counts successive
   kills at most four seconds apart. Scores carry across rounds. The host sends a row to the other machines when any of its
   nine shared columns changes. Player streaks and the last kill time stay local.
   Taking the address of an argument keeps its stack slot for later reads. */

#include "game_loop.h"
#include "game_time.h"
#include "player_lifecycle.h"
#include "sound_playback.h"
#include "object_kinds.h"
#include "view_context_storage.h"
#include "player_datum.h"
#include "unit_record.h"
#include "layout_checks.h"

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include <string.h>
#include <float.h>
#include "x87_round.h"
#include "slot_handler.h"
#include "game_results_snapshot.h"
#include "game_results_object.h"
#include "game_engine_shared_rules.h"

#include "multiplayer_score_tracking.h"
#include "simulation_entity_create.h"
#include "game_results_record_and_updates.h"
#include "game_results_recording.h"
#include "player_betrayal_limits.h"
#include "game_allegiances.h"
#include "game_engine_state_queries.h"
#include "player_betrayal_prompt.h"
#include "render_queue.h"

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

// Counts a player's death by its cause and with it a suicide or the killer's betrayal. Ends both of the
// victim's streaks. A suicide takes precedence over a betrayal when both flags are set.
// @retail 0x1ea770
void game_engine_record_death(byte damage_code, long player_index, s_statborg *statistics,
	long killer_index, bool suicide, bool betrayal)
{
	long damage_category = game_results_category_from_damage_type(damage_code);
	// The statistics pointer and the killer's slot stay on the stack to match the original's code.
	s_statborg *const volatile *statistics_reference = &statistics;
	long volatile killer_slot = killer_index & k_record_pool_index_mask;
	long index = player_index & k_record_pool_index_mask;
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
	long index = player_index & k_record_pool_index_mask;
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
			result = g_game_results.counters.player_counters[index][k_longest_streak_counter].value;
		previous_best = result;
	}
	++statistics->players[index].kill_streak;
	// The lookup reaches statistics->players[index] from the table header.
	// Its player member skips the four header bytes after stepping by the size of each row.
	// The streak, chain and last kill time all use this same base.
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
				s_game_results_counter *counter = &g_game_results.counters.player_counters[index][k_longest_streak_counter];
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
				result = g_game_results.counters.team_counters[team][k_longest_streak_counter].value;
			team_maximum = result;
		}
		if ((short)team_maximum < row->player.kill_streak)
			game_results_set_statistic(NONE, team, k_longest_streak_counter, row->player.kill_streak);
	}

	// A kill soon enough after the last one adds to the chain. Both fields are reached by byte offset to match
	// the original's code.
	if (*(long *)((byte *)row + (long)offsetof(s_statborg_player_lookup, player.last_kill_time)) >= chain_cutoff)
		++*(short *)((byte *)row + (long)offsetof(s_statborg_player_lookup, player.kill_chain));
	else
		*(short *)((byte *)row + (long)offsetof(s_statborg_player_lookup, player.kill_chain)) = 1;
	row->player.last_kill_time = g_game_time_globals->game_time;
	game_engine_multiplayer_state()->flags |= k_scores_changed;
}

void game_results_record_kill(long player_index, long victim_index, byte damage_code);

void game_results_add_versus_statistic(long player_slot, long statistic_index, long opponent_slot, long delta);
void game_engine_record_betrayal_assist(long victim_index, long player_index, s_statborg_columns *table);

// Returns true if this player appears earlier in the list of assists or betrayal assists.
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
void __stdcall game_engine_score_unit_death(s_statborg *score_table, long object_index, long reported_player,
	word reported_team, byte reported_damage_code)
{
	if (!score_table->valid)
		return;
	s_statborg *statistics = score_table;
	long victim = unit_get_player_index(object_index);
	long victim_team = NONE;
	long killer_team = NONE;
	long killer = NONE;
	byte damage_code = reported_damage_code;
	if (victim != NONE)
		victim_team = ((s_player_datum *)g_player_records->data)[victim & k_record_pool_index_mask].team;
	long chain_cutoff = game_time_clock_tick_count() -
		real_to_long((real)g_game_time_globals->ticks_per_second * k_kill_chain_seconds);
	long credit_cutoff = game_time_clock_tick_count() -
		real_to_long((real)g_game_time_globals->ticks_per_second * k_kill_credit_seconds);
	s_unit_record *unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);

	// An enemy named in the report has exclusive claim to the kill.
	short reported_damage_source_index = NONE;
	bool consider_other_attackers = true;
	if (reported_player != NONE && game_is_team_hostile((short)victim_team, (short)reported_team))
		consider_other_attackers = false;
	short credited_damage_source_index = NONE;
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
			reported_damage_source_index = i;
		else
		{
			if (!consider_other_attackers)
				continue;
			s_player_datum *player = (s_player_datum *)record_pool_lookup(g_player_records, player_index);
			if (!player || !game_is_team_hostile((short)victim_team, player->team))
				continue;
		}
		// The unsigned cutoff excludes all normal hit times during the first six seconds.
		if ((dword)record->time > (dword)credit_cutoff && record->amount > most_damage)
		{
			credited_damage_source_index = i;
			most_damage = record->amount;
		}
	}

	// Only a valid damage source can set the threshold for assists.
	if (credited_damage_source_index == NONE)
		credited_damage_source_index = reported_damage_source_index;
	bool kill_uncredited = false;
	real assist_threshold = 0.0f;
	long assist_count = 0;
	long betrayal_assist_count = 0;
	if (credited_damage_source_index != NONE)
	{
		s_unit_damage_source const *selected_record = &unit->damage_sources[credited_damage_source_index];
		damage_code = unit->damage_codes[credited_damage_source_index];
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
		s_player_datum *player = (s_player_datum *)(g_player_records->data + (killer & k_record_pool_index_mask) * (long)sizeof(s_player_datum));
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
		s_player_datum *player = (s_player_datum *)(g_player_records->data + (killer & k_record_pool_index_mask) * (long)sizeof(s_player_datum));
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
								(driver->controlling_player & k_record_pool_index_mask) * (long)sizeof(s_player_datum));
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
			long killer_slot = killer & k_record_pool_index_mask;
			long victim_slot = victim & k_record_pool_index_mask;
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

// Adds delta, as a signed short, to one column of a player's row and keeps it within the score limits.
// If counter is not NONE and game results are enabled and unlocked, the results table records
// the new total under counter, subject to its own limits.
// Team variants can apply the same change to the player's team.
// @retail 0x1e9ce0
void game_engine_add_player_statistic(long player_index, long counter, s_statborg *statistics,
	long column, long delta, bool by_team)
{
	long index = player_index & k_record_pool_index_mask;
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

// Sets one column of a player's row to zero and marks the entire row for replication.
// @retail 0x1e9c90
void game_engine_clear_player_statistic(long player_index, long column, s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	long index = player_index & k_record_pool_index_mask;
	(*table_reference)->players[index][column] = 0;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
}

// Clears a player's entire row, also the streaks and last kill time outside the replicated part.
// @retail 0x1e9f40
void game_engine_reset_player_statistics(long player_index, s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	long index = player_index & k_record_pool_index_mask;
	memset((*table_reference)->players[index], 0, sizeof(table->players[index]));
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
}

// Adds each player's and team's round score to its match total and resets player kill streaks
// and multiple-kill counts. Clears the round scores unless the finish countdown has started.
// @retail 0x1e97b0
void game_engine_accumulate_round_scores(s_statborg *table)
{
	s_statborg *const *table_reference = &table;
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		s_statborg_player *row = &(*table_reference)->players[i];
		row->kill_streak = 0;
		row->last_kill_time = 0;
		row->kill_chain = 0;
		if (row->round_score != 0)
		{
			row->total_score += row->round_score;
			if (!g_current_game->finish_countdown_started)
				row->round_score = 0;
			if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
				simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << i);
		}
	}
	long team = 0;
	do
	{
		s_statborg_team *row = &(*table_reference)->teams[team];
		if (row->round_score != 0)
		{
			row->total_score += row->round_score;
			if (!g_current_game->finish_countdown_started)
				row->round_score = 0;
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

// Copy the changed columns and return true if all columns already matched.
// The caller can omit an unchanged row from the update.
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

// Brings the score packet up to date with the selected rows of the table. In the mask, bits 0 through 15 select
// players and bits 16 through 23 select teams. On return it identifies only the rows that changed in the packet.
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
	// Both rows run in the same order. Round score and total score come first, then kills,
	// deaths, suicides, betrayals, assists, rounds won and betrayal assists.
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

// Copies the selected player and team rows from a score packet into the table and returns true.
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
							long index = player_index & k_record_pool_index_mask;
							if (index < g_player_records->high_water_index)
							{
								s_player_datum *entry = (s_player_datum *)(g_player_records->data + index * g_player_records->size);
								if (entry->identifier && entry->identifier == player_index >> k_record_pool_salt_shift)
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

// Exchanges the rows of two players and marks both for replication. A distributed client, whose state comes
// from the host, leaves the swap to it.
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

// Counts a betrayal assist and records the assisting player as a betrayer.
// The victim's prompt names the first betrayer recorded. An assist can fill that slot before the death is recorded.
// @retail 0x1ea880
void game_engine_record_betrayal_assist(long victim_index, long player_index, s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	if (player_index != NONE && victim_index != player_index)
	{
		long index = player_index & k_record_pool_index_mask;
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

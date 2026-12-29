// @flags /O2 /arch:SSE /Gr
/* Keeps the score table of a multiplayer match (s_statborg), which has a row of counts for each player and team.
   Start at game_engine_score_unit_death. It works out from the damage that a unit has taken who killed it and who
   helped, and has the death, the kill, the assists and any betrayal counted. A kill streak counts the kills of one
   life, a kill chain those that follow each other within four seconds.
   Most of these counts also go into the game results (g_game_results). That is a second record of the match, which
   serves the statistics after the game and the upload. Its counters have limits of their own.
   The functions after game_engine_score_unit_death change single columns, clear or swap the rows of players and add
   the round scores to the match totals.
   The host sends the table to the clients through its simulation entity, a record that the simulation keeps the same
   on all machines. A change marks the row in the entity. The mark has an effect only on the host, and only while the
   match has a game type and such an entity. game_engine_build_statistics_update then picks the marked rows that
   differ from the entity's copy, and game_engine_apply_statistics_update puts them into a client's table. Only the
   nine columns that players and teams share travel. Streaks, chains and last kill times do not.
   A local named ..._reference holds the address of a parameter. This keeps the parameter on the stack, as in the
   original's code. */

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

enum
{
	/* The top two bits of a damage code modify the kind of damage in the other six. damage.h calls the bit of a
	   headshot k_damage_lethal_region. */
	k_damage_modifier_mask = 0xc0,
	k_headshot_modifier = 0x40,

	/* every attacker that a unit remembers, and the driver of the killer's vehicle */
	k_assist_capacity = k_unit_damage_source_count + 1
};

#define k_kill_chain_seconds 4.0f
#define k_kill_credit_seconds 6.0f
#define k_assist_damage_fraction 0.4f

// The same table as s_statborg, with each row as an array. A column number (k_kills_field and the others in
// game_engine_shared_rules.h) selects the count.
struct s_statborg_columns
{
	long header;  // s_statborg::valid and its padding
	short players[k_variant_player_limit][k_player_score_columns];
	short teams[k_variant_team_limit][k_replicated_score_columns];
};
CHECK_SIZE(s_statborg_columns, sizeof(s_statborg));
CHECK_OFFSET(s_statborg_columns, players, offsetof(s_statborg, players));
CHECK_OFFSET(s_statborg_columns, teams, offsetof(s_statborg, teams));

// Counts the death of a player and ends the player's kill streak and chain.
// A suicide also counts as one of the victim's suicides. If it is none, a betrayal by a known killer counts as one
// of the killer's betrayals. The victim's prompt to remove a betrayer then names the killer, unless it already names
// somebody. A killer who plays on this machine is also reported to player_betrayal_limits.cpp.
// @retail 0x1ea770
void game_engine_record_death(byte damage_code, long victim_index, s_statborg *statistics,
	long killer_index, bool suicide, bool betrayal)
{
	long damage_category = game_results_category_from_damage_type(damage_code);
	// The statistics pointer and the killer's slot stay on the stack to match the original's code.
	s_statborg *const volatile *statistics_reference = &statistics;
	long volatile killer_slot = killer_index & k_record_pool_index_mask;
	long victim_slot = victim_index & k_record_pool_index_mask;
	s_statborg *first_statistics = *statistics_reference;
	game_engine_add_player_statistic(victim_index, _game_statistic_deaths, first_statistics, k_deaths_field, 1, true);
	game_results_add_category_statistic(victim_slot, _game_category_statistic_deaths, damage_category, 1);
	if (suicide)
	{
		game_engine_add_player_statistic(victim_index, _game_statistic_suicides, statistics, k_suicides_field, 1, true);
		game_results_add_category_statistic(victim_slot, _game_category_statistic_suicides, damage_category, 1);
	}
	else if (betrayal && killer_index != NONE)
	{
		if (((s_player_datum *)g_player_records->data)[killer_slot].user_index != NONE)
			player_betrayal_record_kill(killer_index);
		game_engine_add_player_statistic(killer_index, _game_statistic_betrayals, statistics, k_betrayals_field, 1, true);
		game_results_add_category_statistic(killer_slot, _game_category_statistic_betrayals, damage_category, 1);
		game_engine_record_betrayer(victim_index, killer_index);
	}
	statistics->players[victim_slot].kills_this_life = 0;
	statistics->players[victim_slot].rapid_kill_chain = 0;
	statistics->players[victim_slot].last_kill_time = NONE;
	game_engine_multiplayer_state()->flags |= k_scores_changed;
}

// Credits a player with a kill and adds it to the player's kill streak and chain.
// The game results count the kill by its kind of damage, and headshots a second time. They also keep the longest
// streak of the player and, in a team variant, of the player's team.
// chain_cutoff is the earliest tick at which the previous kill still belongs to the same chain.
// @retail 0x1ea5b0
void game_engine_record_kill(long player_index, s_statborg *statistics, long chain_cutoff, byte damage_code)
{
	long damage_category = game_results_category_from_damage_type(damage_code);
	long player_slot = player_index & k_record_pool_index_mask;
	s_player_datum *player = ((s_player_datum *)g_player_records->data) + player_slot;
	game_engine_add_player_statistic(player_index, _game_statistic_kills, statistics, k_kills_field, 1, true);
	game_results_add_category_statistic(player_slot, _game_category_statistic_kills, damage_category, 1);
	if ((damage_code & k_damage_modifier_mask) == k_headshot_modifier)
		game_results_add_category_statistic(player_slot, _game_category_statistic_headshots, damage_category, 1);

	// The player's longest streak so far. A longer one replaces it, within the limits of the results.
	long previous_best = NONE;
	if (g_game_results.enabled)
	{
		long result = NONE;
		if (player_slot != NONE)
			result = g_game_results.counters.player_counters[player_slot][_game_statistic_longest_kill_streak].value;
		previous_best = result;
	}
	++statistics->players[player_slot].kills_this_life;
	// row->player is statistics->players[player_slot]. The rows are counted from the start of the table, and the
	// player member skips the four bytes in front of the first row, to match the original's code.
	s_statborg_player_lookup *row = (s_statborg_player_lookup *)((byte *)statistics + player_slot * (long)sizeof(s_statborg_player));
	short streak = row->player.kills_this_life;
	if ((short)previous_best < streak)
	{
		long streak_length = streak;
		// A locked results table still supplies the previous best but cannot record a new one.
		if (g_game_results.enabled && !g_game_results.locked)
		{
			long minimum = g_game_results_statistic_table[_game_statistic_longest_kill_streak].minimum;
			long maximum = g_game_results_statistic_table[_game_statistic_longest_kill_streak].maximum;
			if (player_slot != NONE)
			{
				s_game_results_counter *counter = &g_game_results.counters.player_counters[player_slot][_game_statistic_longest_kill_streak];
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
				result = g_game_results.counters.team_counters[team][_game_statistic_longest_kill_streak].value;
			team_maximum = result;
		}
		if ((short)team_maximum < row->player.kills_this_life)
			game_results_set_statistic(NONE, team, _game_statistic_longest_kill_streak, row->player.kills_this_life);
	}

	// A kill soon enough after the last one adds to the chain. Both fields are reached by byte offset to match
	// the original's code.
	if (*(long *)((byte *)row + (long)offsetof(s_statborg_player_lookup, player.last_kill_time)) >= chain_cutoff)
		++*(short *)((byte *)row + (long)offsetof(s_statborg_player_lookup, player.rapid_kill_chain));
	else
		*(short *)((byte *)row + (long)offsetof(s_statborg_player_lookup, player.rapid_kill_chain)) = 1;
	row->player.last_kill_time = g_game_time_globals->game_time;
	game_engine_multiplayer_state()->flags |= k_scores_changed;
}

// The next two are in game_results_recording.cpp, the third is further down in this file.
void game_results_record_kill(long killer_index, long victim_index, byte damage_code);
void game_results_add_versus_statistic(long player_slot, long statistic_index, long opponent_slot, long delta);
void game_engine_record_betrayal_assist(long victim_index, long player_index, s_statborg_columns *table);

// Returns true if the player is one of the first count entries of the list.
static inline bool player_list_contains(long const *players, long count, long player_index)
{
	for (long i = 0; i < count; ++i)
		if (player_index == players[i])
			return true;
	return false;
}

/* Scores the death of a unit. Decides which player killed it, credits the kill and the assists and counts a suicide
   or betrayal. If the unit was a player's, the game can also announce the death and starts the respawn delay
   (game_engine_player_death). Nothing happens while the table is not valid, as between two rounds.
   The damage report supplies the damage owner's player and team, either of which can be NONE.
   If it names a player and the reported team is hostile to the victim's, that player has sole claim to the kill.
   Otherwise the game takes the largest recent damage record for the reported player or a current enemy of the
   victim. A hit by the same player or object refreshes a record. The cutoff is six seconds ago, but no record
   qualifies in the first six seconds of the game. If none qualifies, the reported player gets the kill.
   In any case the killer needs a valid player record.
   The kill is credited only if the victim is a player and hostile to the killer's present team. */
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

	// This test takes the team in the report. The killer's present team decides further down whether the kill counts.
	short reported_damage_source_index = NONE;
	bool consider_other_attackers = true;
	if (reported_player != NONE && game_is_team_hostile((short)victim_team, (short)reported_team))
		consider_other_attackers = false;
	short selected_damage_source_index = NONE;
	real most_damage = -FLT_MAX;
	s_unit_damage_source *record;
	short i;

	// This finds the largest total among recent qualifying records. Each record holds the time of the last hit
	// that matched its player or object and the accumulated damage, including hits before the cutoff. This loop and
	// the one for the assists walk the records with the same pointer to match the original's code.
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
		// In the first six seconds of the game the cutoff is negative. Read as unsigned it is later than any hit, so
		// that none qualifies.
		if ((dword)record->time > (dword)credit_cutoff && record->amount > most_damage)
		{
			selected_damage_source_index = i;
			most_damage = record->amount;
		}
	}

	// Without a recent hit the reported player's record counts, however old. The killer's record also sets the damage
	// that an assist needs. A killer known from the report alone leaves that at zero. This skips assists from
	// damage records. The driver can still earn an assist.
	if (selected_damage_source_index == NONE)
		selected_damage_source_index = reported_damage_source_index;
	bool kill_uncredited = false;
	real assist_threshold = 0.0f;
	long assist_count = 0;
	long betrayal_assist_count = 0;
	if (selected_damage_source_index != NONE)
	{
		s_unit_damage_source const *selected_record = &unit->damage_sources[selected_damage_source_index];
		damage_code = unit->damage_codes[selected_damage_source_index];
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

	// The kill of an enemy player is credited. Any other adds to the killer's uncredited kills instead. If the victim
	// is a player, the counts between the two players further down take both kinds, and game_engine_record_death can
	// count the kill as a betrayal.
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
	// Now those who helped to kill a player. A positive threshold lets all four records count, however old.
	// A valid player other than the killer must exceed 40% of the killer's damage unless named in the report.
	// An enemy of the victim gets an assist. A nonhostile player other than the victim gets a betrayal assist.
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

	// If the killer of an enemy is a passenger, the driver can earn an assist even without dealing damage.
	// The driver must be another unit controlled by an enemy of the victim.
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
		// This comes before the death clears the victim's streak, since ending a streak of five or more
		// can earn an announcement if no chain or streak announcement takes priority.
		game_engine_player_death(killer, victim, kill_uncredited, damage_code);
		if (killer != NONE)
		{
			long killer_slot = killer & k_record_pool_index_mask;
			long victim_slot = victim & k_record_pool_index_mask;
			game_results_add_versus_statistic(killer_slot, _versus_kills, victim_slot, 1);
			game_results_add_versus_statistic(victim_slot, _versus_deaths, killer_slot, 1);
		}
	}

	// The driver may already be in the list for damage. Each of the two lists counts a player once.
	for (long i = 0; i < assist_count; ++i)
	{
		if (!player_list_contains(assists, i, assists[i]))
		{
			game_engine_add_player_statistic(assists[i], _game_statistic_assists, statistics, k_assists_field, 1, true);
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

// Adds delta, as a signed short, to one column of a player's row, within plus or minus k_statistic_limit, and marks
// the row for the clients.
// Unless counter is NONE, the game results record the new total under that statistic (e_game_statistic) while they
// are enabled and not locked, within limits of their own.
// With by_team set, a team variant adds delta to the row of the player's team too.
// @retail 0x1e9ce0
void game_engine_add_player_statistic(long player_index, long counter, s_statborg *statistics,
	long column, long delta, bool by_team)
{
	long player_slot = player_index & k_record_pool_index_mask;
	((s_statborg_columns *)statistics)->players[player_slot][column] = (short)CLAMP_TO_RANGE(
		((s_statborg_columns *)statistics)->players[player_slot][column] + (short)delta, -k_statistic_limit, k_statistic_limit);
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << player_slot);
	if (counter != NONE)
		game_results_set_statistic(player_slot, NONE, counter, ((s_statborg_columns *)statistics)->players[player_slot][column]);
	if (by_team && game_engine_is_team_variant())
	{
		s_player_datum *player = (s_player_datum *)datum_get_absolute_inlined(g_player_records, player_slot);
		if (player && player->team != NONE)
			game_engine_add_team_statistic(player->team, statistics, column, counter, delta);
	}
}

// Sets one column of a player's row to zero and marks the row for the clients.
// @retail 0x1e9c90
void game_engine_clear_player_statistic(long player_index, long column, s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	long player_slot = player_index & k_record_pool_index_mask;
	(*table_reference)->players[player_slot][column] = 0;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << player_slot);
}

// Clears a player's entire row and marks it for the clients. The streak, the chain and the last kill time are cleared
// here too, but do not travel.
// @retail 0x1e9f40
void game_engine_reset_player_statistics(long player_index, s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	long player_slot = player_index & k_record_pool_index_mask;
	memset((*table_reference)->players[player_slot], 0, sizeof(table->players[player_slot]));
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << player_slot);
}

// Adds the round score of each player and team to its match total and ends all kill streaks and chains.
// This happens before each round and at the end of the match. The round scores then start again from zero, but those
// of the last round stay once the finish countdown has started.
// @retail 0x1e97b0
void game_engine_accumulate_round_scores(s_statborg *table)
{
	s_statborg *const *table_reference = &table;
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		s_statborg_player *row = &(*table_reference)->players[i];
		row->kills_this_life = 0;
		row->last_kill_time = 0;
		row->rapid_kill_chain = 0;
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

// The state of the table's simulation entity: a copy of the first nine columns of each row, the part of the table that
// travels to the clients. It is the same record as s_statborg_data in game_engine_entity_definitions.cpp. The
// two-dimensional arrays match the original's code when scores are applied.
struct s_replicated_scores
{
	short players[k_variant_player_limit][k_replicated_score_columns];
	short teams[k_variant_team_limit][k_replicated_score_columns];
};
CHECK_SIZE(s_replicated_scores, 0x1b0);

// Copies the nine shared columns from the source row and returns true if all of them were the same already.
// The caller can then leave the row out of the update.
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

// Brings the entity's copy of the scores up to date with the selected rows of the table and leaves in the mask only
// those that differed. Unchanged rows leave this mask. The simulation can still resend a row after packet loss.
// It sends as many requested rows as fit into a network packet (write_update in game_engine_entity_definitions.cpp).
// score_table is an s_statborg_columns and entity_state an s_replicated_scores.
// mask_address points to a dword. Its bits 0 through 15 select players and bits 16 through 23 select teams.
// @retail 0x1e98e0
void __stdcall game_engine_build_statistics_update(void *score_table, long mask_address, void *entity_state)
{
	void *const *table_reference = &score_table;
	const long *mask_reference = &mask_address;
	void *const *entity_state_reference = &entity_state;
	s_statborg_columns *table = (s_statborg_columns *)*table_reference;
	s_replicated_scores *entity_scores = (s_replicated_scores *)*entity_state_reference;
	dword *mask = (dword *)*mask_reference;
	dword changed = 0;

	// The players' rows are copied, and those that are unchanged leave the mask.
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		dword selected = 1u << i;
		if (selected & *mask)
		{
			if (!update_player_score_row(entity_scores->players[i], table->players[i]))
				changed |= selected;
			else
				changed &= ~selected;
		}
	}

	// The same for the teams. To match the original's code, source points to the column of kills in the table and
	// destination to that of betrayal assists in the entity's copy. Each index is the way from there to the named
	// column.
	short const *source = table->teams[0] + k_kills_field;
	for (long team = 0; team < k_variant_team_limit; source += k_replicated_score_columns, team++)
	{
		if (*mask & (1 << (team + k_variant_player_limit)))
		{
			short *destination = entity_scores->teams[team] + k_betrayal_assists_field;
			bool same = true;
			if (destination[k_round_score_field - k_betrayal_assists_field] != source[k_round_score_field - k_kills_field])
			{
				destination[k_round_score_field - k_betrayal_assists_field] = source[k_round_score_field - k_kills_field];
				same = false;
			}
			if (destination[k_total_score_field - k_betrayal_assists_field] != source[k_total_score_field - k_kills_field])
			{
				destination[k_total_score_field - k_betrayal_assists_field] = source[k_total_score_field - k_kills_field];
				same = false;
			}
			if (destination[k_kills_field - k_betrayal_assists_field] != source[k_kills_field - k_kills_field])
			{
				destination[k_kills_field - k_betrayal_assists_field] = source[k_kills_field - k_kills_field];
				same = false;
			}
			if (destination[k_deaths_field - k_betrayal_assists_field] != source[k_deaths_field - k_kills_field])
			{
				destination[k_deaths_field - k_betrayal_assists_field] = source[k_deaths_field - k_kills_field];
				same = false;
			}
			if (destination[k_suicides_field - k_betrayal_assists_field] != source[k_suicides_field - k_kills_field])
			{
				destination[k_suicides_field - k_betrayal_assists_field] = source[k_suicides_field - k_kills_field];
				same = false;
			}
			if (destination[k_betrayals_field - k_betrayal_assists_field] != source[k_betrayals_field - k_kills_field])
			{
				destination[k_betrayals_field - k_betrayal_assists_field] = source[k_betrayals_field - k_kills_field];
				same = false;
			}
			if (destination[k_assists_field - k_betrayal_assists_field] != source[k_assists_field - k_kills_field])
			{
				destination[k_assists_field - k_betrayal_assists_field] = source[k_assists_field - k_kills_field];
				same = false;
			}
			if (destination[k_rounds_won_field - k_betrayal_assists_field] != source[k_rounds_won_field - k_kills_field])
			{
				destination[k_rounds_won_field - k_betrayal_assists_field] = source[k_rounds_won_field - k_kills_field];
				same = false;
			}
			if (destination[k_betrayal_assists_field - k_betrayal_assists_field] != source[k_betrayal_assists_field - k_kills_field])
			{
				destination[k_betrayal_assists_field - k_betrayal_assists_field] = source[k_betrayal_assists_field - k_kills_field];
				same = false;
			}
			if (!same)
				changed |= 1 << (team + k_variant_player_limit);
			else
				changed &= ~(1 << (team + k_variant_player_limit));
		}
	}
	*mask = changed;
}

// Copies the selected rows of the host's scores, which stand in entity_state, into the client's table and always
// returns true. If a player of this machine has new betrayals or betrayal assists, each one is also reported to
// player_betrayal_limits.cpp, as game_engine_record_death and game_engine_record_betrayal_assist do on the host.
// @retail 0x1e9ad0
bool __stdcall game_engine_apply_statistics_update(void *score_table, long mask, void *entity_state)
{
	s_statborg_columns *table = (s_statborg_columns *)score_table;
	s_replicated_scores *entity_scores = (s_replicated_scores *)entity_state;
	for (long i = 0; i < k_variant_player_limit; i++)
	{
		short *row = table->players[i];
		if (mask & (1 << i))
		{
			for (long column = 0; column < k_replicated_score_columns; column++)
			{
				if (column == k_betrayals_field || column == k_betrayal_assists_field)
				{
					// The rise in the count is the number of new betrayals or betrayal assists.
					long count = entity_scores->players[i][column] - row[column];
					if (count > 0)
					{
						long player_index = NONE;
						if (datum_get_absolute_inlined(g_player_records, i))
							player_index = data_datum_index(g_player_records, i);
						if (player_index != NONE)
						{
							s_player_datum *player = NULL;
							long player_slot = player_index & k_record_pool_index_mask;
							if (player_slot < g_player_records->high_water_index)
							{
								s_player_datum *entry = (s_player_datum *)(g_player_records->data + player_slot * g_player_records->size);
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
				row[column] = entity_scores->players[i][column];
			}
		}
	}
	// A team's row needs no such report, since its betrayals are those of the players above.
	for (long team = 0; team < k_variant_team_limit; team++)
	{
		if (mask & (1 << (team + k_variant_player_limit)))
		{
			short *destination = &table->teams[team][0];
			for (long column = 0; column < k_replicated_score_columns; column++)
				destination[column] = entity_scores->teams[team][column];
		}
	}
	return true;
}

// Exchanges the entire rows of two players and marks both for the clients.
// Does nothing on a distributed client, whose table follows the host's.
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

// Counts a betrayal assist for a player who helped to kill a nonhostile player and marks the player's row for the
// clients.
// Does nothing if that player is NONE or the victim. A player of this machine is also reported to
// player_betrayal_limits.cpp. The victim's prompt to remove a betrayer names the first one recorded. That can be this
// player rather than the killer, since game_engine_score_unit_death counts the assists before the betrayal.
// @retail 0x1ea880
void game_engine_record_betrayal_assist(long victim_index, long player_index, s_statborg_columns *table)
{
	s_statborg_columns *const *table_reference = &table;
	if (player_index != NONE && victim_index != player_index)
	{
		long player_slot = player_index & k_record_pool_index_mask;
		if (((s_player_datum *)g_player_records->data)[player_slot].user_index != NONE)
			player_betrayal_record_assist(player_index);
		game_engine_record_betrayer(victim_index, player_index);
		short *entry = &(*table_reference)->players[player_slot][k_betrayal_assists_field];
		long total = *entry + 1;
		if (total < -k_statistic_limit)
			total = -k_statistic_limit;
		else if (total > k_statistic_limit)
			total = k_statistic_limit;
		*entry = (short)total;
		if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
			simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << player_slot);
	}
}

// Adds delta to one column of a team's row, within plus or minus k_statistic_limit, and marks the row for the clients.
// Unless counter is NONE, the game results record the new total too while enabled and unlocked,
// within limits of their own.
// delta is volatile so that it stays on the stack, as in the original's code.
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

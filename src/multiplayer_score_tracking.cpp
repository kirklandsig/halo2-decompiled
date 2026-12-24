// @flags /O2 /arch:SSE /Gr
/* Multiplayer scoring uses the victim's damage history to credit kills, assists and betrayals.
   Player and team scores carry across rounds, and other machines receive changes by row.
   This file also handles difficulty modifiers, loading progress and on-screen hints. */

#include "view_context_storage.h"
struct short_rectangle2d;
void text_draw_string(short_rectangle2d const *bounds, word const *text, void const *clip, void const *position, long line_gap, real scale, long color, void const *shadow);

#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "data_array.h"
#include <string.h>
#include <float.h>
#include <xmmintrin.h>
#include "slot_handler.h"
#include "input_record.h"
#include "game_engine_shared_rules.h"
#include "player_queries.h"
#include "game_engine_events.h"
#include "sound_playback.h"

real game_lookup_difficulty_modifier(short column, short row);

// AI and damage calculations use the selected difficulty during a campaign and Normal elsewhere.
// @retail 0x1e9700
real game_get_campaign_modifier(short row)
{
	long difficulty = 1;

	if (g_current_game_options->state == 1)
		difficulty = g_current_game_options->difficulty;
	return game_lookup_difficulty_modifier(difficulty, row);
}

/* The first nine player fields hold the round score, total score, kills, deaths, suicides,
   betrayals, assists, rounds won and betrayal assists. The rest include both streaks and
   the time of the last kill. */
struct s_object_values
{
	long field_0;
	short values[16][14];
	short team_values[8][9];
};

void simulation_entity_mark_changed(long index, dword mask);
struct s_statborg;
void game_results_set_statistic(long index, long team, long counter, long value);
void game_engine_add_team_statistic(long team, s_statborg *statistics, long field, long counter, short delta);
long game_results_category_from_damage_type(byte code);
void game_results_add_category_statistic(long player_index, long counter, long code, long delta);
void player_betrayal_record_kill(long player_index);

// The second argument identifies the betrayer shown in the victim's prompt.
void game_engine_record_betrayer(long player_index, long arg_1f407d_2);
void game_engine_add_player_statistic(long player_index, long counter, s_statborg *statistics, long field, long delta, bool by_team);

// The game records the cause of death and ends both of the victim's streaks.
// A suicide takes precedence over a betrayal when both flags are set.
// @retail 0x1ea770
void game_engine_record_death(byte code, long player_index, s_statborg *statistics, long other_player_index, bool self, bool friendly)
{
	long kind = game_results_category_from_damage_type(code);
	s_statborg *const volatile *statistics_reference = &statistics;
	long volatile other = other_player_index & 0xffff;
	long index = player_index & 0xffff;
	s_statborg *first_statistics = *statistics_reference;
	game_engine_add_player_statistic(player_index, 9, first_statistics, 3, 1, true);
	game_results_add_category_statistic(index, 1, kind, 1);
	if (self)
	{
		game_engine_add_player_statistic(player_index, 11, statistics, 4, 1, true);
		game_results_add_category_statistic(index, 3, kind, 1);
	}
	else if (friendly && other_player_index != NONE)
	{
		if (((s_event_player *)g_player_records->data)[other].local_index != NONE)
			player_betrayal_record_kill(other_player_index);
		game_engine_add_player_statistic(other_player_index, 10, statistics, 5, 1, true);
		game_results_add_category_statistic(other, 2, kind, 1);
		game_engine_record_betrayer(player_index, other_player_index);
	}
	*(short *)((byte *)statistics + index * 0x1c + 0x16) = 0;
	*(short *)((byte *)statistics + index * 0x1c + 0x18) = 0;
	*(long *)((byte *)statistics + index * 0x1c + 0x1c) = NONE;
	// Bit 5 tells game_engine_refresh_round_leaders to rebuild the standings.
	game_engine_multiplayer_state()->flags |= 0x20;
}

// A streak can set both player and team records. For multiple kills, threshold is the
// earliest qualifying tick for the previous kill, exactly four seconds before this one.
// @retail 0x1ea5b0
void game_engine_record_kill(long player_index, s_statborg *statistics, long threshold, byte code)
{
	long kind = game_results_category_from_damage_type(code);
	long index = player_index & 0xffff;
	s_player_datum *player = ((s_player_datum *)g_player_records->data) + index;
	game_engine_add_player_statistic(player_index, 7, statistics, 2, 1, true);
	game_results_add_category_statistic(index, 0, kind, 1);
	// The low six bits select the damage type. A value of 1 in the high two bits marks a headshot.
	if ((code & 0xc0) == 0x40) game_results_add_category_statistic(index, 6, kind, 1);
	long old_maximum = NONE;
	if (g_game_results.enabled)
	{
		long result = NONE;
		if (index != NONE) result = g_game_results.counters.groups[index][12].value;
		old_maximum = result;
	}
	++*(short *)((byte *)statistics + index * 0x1c + 0x16);
	byte *row = (byte *)statistics + index * 0x1c;
	short consecutive = *(short *)(row + 0x16);
	if ((short)old_maximum < consecutive)
	{
		long value = consecutive;
		// Checking the first byte of the results object again matches the original code.
		if (g_game_results.enabled && !g_game_results.locked)
		{
			long minimum = g_game_results_statistic_table[12].minimum;
			long maximum = g_game_results_statistic_table[12].maximum;
			if (index != NONE)
			{
				s_input_counter *counter = &g_game_results.counters.groups[index][12];
				counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
			}
		}
	}
	if (game_engine_is_team_variant() && player->team != NONE)
	{
		long team = player->team;
		long team_maximum = NONE;
		if (g_game_results.enabled)
		{
			long result = NONE;
			if (team != NONE) result = g_game_results.counters.counters[team][12].value;
			team_maximum = result;
		}
		if ((short)team_maximum < *(short *)(row + 0x16)) game_results_set_statistic(NONE, team, 12, *(short *)(row + 0x16));
	}
	if (*(long *)(row + 0x1c) >= threshold) ++*(short *)(row + 0x18);
	else *(short *)(row + 0x18) = 1;
	*(long *)(row + 0x1c) = g_game_time_globals->game_time;
	*(dword *)g_multiplayer_match_state |= 0x20;
}

struct s_object;
s_object *object_try_get(long object_index, dword types);
bool game_is_team_hostile(short team, short other_team);

// The second player is the victim.
void game_results_record_kill(long player_index, long arg_1f407d_2, byte code);
long object_get_root(long object_index);
void game_engine_player_death(long attacker_index, long victim_index, bool betrayal, byte damage);

// The third argument is the other player's slot. Counter 0 counts kills and counter 1 counts deaths.
void game_results_add_versus_statistic(long player_index, long counter, long arg_1f407d_2, long delta);
void game_engine_record_betrayal_assist(long first_player, long player_index, s_object_values *table);

long unit_get_player_index(long unit_index);
long game_time_clock_tick_count(void);
bool game_engine_is_team_game(void);

/* unit_remember_attacker adds damage to an existing source and replaces its time with
   the latest hit. This view of s_unit_damage_source compares the time as an unsigned tick count. */
struct s_damage_record
{
	dword time;
	real amount;
	long object_index;
	long player_index;
};

/* The unit keeps four sources at offset 0x2f0 and a parallel array of their last damage codes. */
struct s_object_damage_view
{
	byte unknown000[0x2f0];
	s_damage_record history[4];
	byte damage_codes[4];
};

static inline bool player_list_contains(long const *players, long count, long player_index)
{
	for (long i = 0; i < count; ++i)
		if (player_index == players[i]) return true;
	return false;
}

/* If the reported attacker is an enemy, only that player can get credit. Otherwise the game
   considers the reported player and enemies active in the last six seconds. The largest damage
   total wins, with the reported player as the fallback. */
// @retail 0x1e9fa0
void __stdcall game_engine_score_unit_death(void *engine_globals, long object_index, long reported_player, word reported_team, byte code)
{
	if (!*(byte *)engine_globals) return;
	s_statborg *statistics = (s_statborg *)engine_globals;
	long victim = unit_get_player_index(object_index);
	long victim_team = NONE;
	long killer_team = NONE;
	long killer = NONE;
	byte damage_code = code;
	if (victim != NONE)
		victim_team = (char)g_player_records->data[(victim & 0xffff) * 0x21c + 0xc0];
	long cutoff = game_time_clock_tick_count() - real_to_long((real)g_game_time_globals->ticks_per_second * 4.0f);
	long recent = game_time_clock_tick_count() - real_to_long((real)g_game_time_globals->ticks_per_second * 6.0f);
	s_object_damage_view *object = *(s_object_damage_view **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
	short reported_slot = NONE;
	bool consider_team = true;
	if (reported_player != NONE && game_is_team_hostile((short)victim_team, (short)reported_team))
		consider_team = false;
	short selected = NONE;
	real best = -FLT_MAX;
	s_damage_record *record;
	short i;
	// Both passes walk the history with the same pointer to match the original code.
	for (i = 0, record = object->history; i < 4; ++i, ++record)
	{
		long player_index = record->player_index;
		if (player_index == NONE) continue;
		if (player_index == reported_player) reported_slot = i;
		else
		{
			if (!consider_team) continue;
			byte *player = record_pool_lookup(g_player_records, player_index);
			if (!player || !game_is_team_hostile((short)victim_team, (char)player[0xc0])) continue;
		}
		// The unsigned cutoff excludes all normal hit times during the first six seconds.
		if (record->time > (dword)recent && record->amount > best)
		{
			selected = i;
			best = record->amount;
		}
	}
	if (selected == NONE) selected = reported_slot;
	bool hostile = false;
	real assist_threshold = 0.0f;
	long assist_count = 0, other_count = 0;
	if (selected != NONE)
	{
		s_damage_record const *selected_record = &object->history[selected];
		damage_code = object->damage_codes[selected];
		if (datum_get_inlined(g_player_records, selected_record->player_index))
		{
			killer = selected_record->player_index;
			assist_threshold = selected_record->amount * 0.4f;
		}
	}
	// When the report and the history agree on the killer, the reported damage code takes priority.
	if (killer != NONE && killer == reported_player) damage_code = code;
	if (killer == NONE && datum_get_inlined(g_player_records, reported_player))
	{
		killer = reported_player;
		damage_code = code;
	}
	if (killer != NONE)
	{
		byte *player = g_player_records->data + (killer & 0xffff) * 0x21c;
		killer_team = (char)player[0xc0];
		if (game_is_team_hostile((short)victim_team, (char)player[0xc0]) && victim != NONE)
		{
			game_results_record_kill(killer, victim, damage_code);
			game_engine_record_kill(killer, statistics, cutoff, damage_code);
		}
		else { ++*(short *)(player + 0x1c4); hostile = true; }
	}
	long assists[5], other_assists[5];
	// Assists use all four records without another time check. A player other than the killer
	// must exceed 40% of the credited damage unless the report names that player.
	if (assist_threshold > 0.0f && victim != NONE)
	{
		record = object->history;
		for (long i = 0; i < 4; ++i)
		{
			byte *player = datum_get_inlined(g_player_records, record->player_index);
			if (player && record->player_index != killer &&
				(record->player_index == reported_player || record->amount > assist_threshold))
			{
				if (game_is_team_hostile((short)victim_team, (char)player[0xc0])) assists[assist_count++] = record->player_index;
				else other_assists[other_count++] = record->player_index;
			}
			++record;
		}
	}
	// A passenger's kill can also earn the driver an assist even if the driver dealt no damage.
	if (killer != NONE && victim != NONE)
	{
		byte *player = g_player_records->data + (killer & 0xffff) * 0x21c;
		if (game_is_team_hostile((short)victim_team, (char)player[0xc0]))
		{
			long killer_unit = *(long *)(player + 0x2c);
			if (killer_unit != NONE)
			{
				long root = object_get_root(killer_unit);
				if ((1 << object_header_get(root)->type) & 3)
				{
					byte *root_unit = (byte *)object_get(root);
					if (*(long *)(root_unit + 0x248) != NONE && *(long *)(root_unit + 0x248) != killer_unit)
					{
						byte *related_unit = (byte *)object_get(*(long *)(root_unit + 0x248));
						if (*(long *)(related_unit + 0x13c) != NONE)
						{
							byte *other = g_player_records->data + (*(long *)(related_unit + 0x13c) & 0xffff) * 0x21c;
							if (game_is_team_hostile((short)victim_team, (char)other[0xc0]) && (dword)assist_count < 5)
								assists[assist_count++] = *(long *)(related_unit + 0x13c);
						}
					}
				}
			}
		}
	}
	if (victim != NONE)
	{
		// Here hostile means the killer is not an enemy. The game checks the victim's streak
		// before resetting it so it can announce the end of a killing spree.
		game_engine_player_death(killer, victim, hostile, damage_code);
		if (killer != NONE)
		{
			long killer_absolute = killer & 0xffff;
			long victim_absolute = victim & 0xffff;
			game_results_add_versus_statistic(killer_absolute, 0, victim_absolute, 1);
			game_results_add_versus_statistic(victim_absolute, 1, killer_absolute, 1);
		}
	}
	for (long i = 0; i < assist_count; ++i)
	{
		if (!player_list_contains(assists, i, assists[i]))
		{
			game_engine_add_player_statistic(assists[i], 8, statistics, 6, 1, true);
			*(dword *)g_multiplayer_match_state |= 0x20;
		}
	}
	for (long i = 0; i < other_count; ++i)
	{
		if (!player_list_contains(other_assists, i, other_assists[i]))
			game_engine_record_betrayal_assist(victim, other_assists[i], (s_object_values *)statistics);
	}
	if (victim != NONE)
	{
		// A suicide follows the report even when the damage history gives another player the kill.
		bool self = reported_player == victim;
		bool friendly = false;
		if (game_engine_is_team_game() && victim_team != NONE && killer_team != NONE && victim_team == killer_team)
			friendly = true;
		game_engine_record_death(damage_code, victim, statistics, killer, self, friendly);
	}
}

// The statistic stays between -30000 and 30000. A counter of NONE skips the game results.
// Team variants can apply the same change to the player's team.
// @retail 0x1e9ce0
void game_engine_add_player_statistic(long player_index, long counter, s_statborg *statistics,
	long field, long delta, bool by_team)
{
	long index = player_index & 0xffff;
	((s_object_values *)statistics)->values[index][field] = (short)CLAMP_TO_RANGE(((s_object_values *)statistics)->values[index][field] + (short)delta, -30000, 30000);
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
	if (counter != NONE) game_results_set_statistic(index, NONE, counter, ((s_object_values *)statistics)->values[index][field]);
	if (by_team && game_engine_is_team_variant())
	{
		byte *player = datum_get_absolute_inlined(g_player_records, index);
		if (player && (char)player[0xc0] != NONE)
			game_engine_add_team_statistic((char)player[0xc0], statistics, field, counter, delta);
	}
}

// Here object_index identifies a player. Clearing one field marks the entire row for replication.
// @retail 0x1e9c90
void game_engine_clear_player_statistic(long object_index, long column, s_object_values *table)
{
	s_object_values *const *table_reference = &table;
	long index = object_index & 0xffff;
	(*table_reference)->values[index][column] = 0;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
}

// A full reset also clears the streaks and last kill time outside the replicated part of the row.
// @retail 0x1e9f40
void game_engine_reset_player_statistics(long object_index, s_object_values *table)
{
	s_object_values *const *table_reference = &table;
	long index = object_index & 0xffff;
	memset((*table_reference)->values[index], 0, sizeof(table->values[index]));
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
}

// Round scores carry into the totals and player streaks start over. During the finish
// countdown the last round's scores stay in the table.
// @retail 0x1e97b0
void game_engine_accumulate_round_scores(s_object_values *table)
{
	s_object_values *const *table_reference = &table;
	for (long i = 0; i < 16; i++)
	{
		short *row = (*table_reference)->values[i];
		row[9] = 0;
		*(long *)&row[12] = 0;
		row[10] = 0;
		if (row[0] != 0)
		{
			row[1] += row[0];
			if (!g_current_game_options->finish_countdown_started)
				row[0] = 0;
			if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
				simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << i);
		}
	}
	long team = 0;
	do
	{
		short *row = (*table_reference)->team_values[team];
		if (row[0] != 0)
		{
			row[1] += row[0];
			if (!g_current_game_options->finish_countdown_started)
				row[0] = 0;
			if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
				simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << (team + 16));
		}
		team++;
	} while (team < 8);
}

// Only the first nine fields of each player row travel with the team scores.
struct s_object_values_packet
{
	short values[16][9];
	short team_values[8][9];
};

struct s_team_value_row
{
	short first;
	short values[8];
};

PRIVATE __forceinline bool update_team_value_row(s_team_value_row *destination, const short *source)
{
	bool same = true;
    short *values = destination->values;
	if (destination->first != source[0]) { destination->first = source[0]; same = false; }
	if (values[0] != source[1]) { values[0] = source[1]; same = false; }
	if (values[1] != source[2]) { values[1] = source[2]; same = false; }
	if (values[2] != source[3]) { values[2] = source[3]; same = false; }
	if (values[3] != source[4]) { values[3] = source[4]; same = false; }
	if (values[4] != source[5]) { values[4] = source[5]; same = false; }
	if (values[5] != source[6]) { values[5] = source[6]; same = false; }
	if (values[6] != source[7]) { values[6] = source[7]; same = false; }
	if (values[7] != source[8]) { values[7] = source[8]; same = false; }
	return same;
}

PRIVATE __forceinline bool update_value_row(short *destination, const short *source)
{
	bool same = true;
	if (destination[0] != source[0]) { destination[0] = source[0]; same = false; }
	if (destination[1] != source[1]) { destination[1] = source[1]; same = false; }
	if (destination[2] != source[2]) { destination[2] = source[2]; same = false; }
	if (destination[3] != source[3]) { destination[3] = source[3]; same = false; }
	if (destination[4] != source[4]) { destination[4] = source[4]; same = false; }
	if (destination[5] != source[5]) { destination[5] = source[5]; same = false; }
	if (destination[6] != source[6]) { destination[6] = source[6]; same = false; }
	if (destination[7] != source[7]) { destination[7] = source[7]; same = false; }
	if (destination[8] != source[8]) { destination[8] = source[8]; same = false; }
	return same;
}

// Bits 0 through 15 select players and bits 16 through 23 select teams. On return the mask
// identifies only the rows that changed in the packet.
// @retail 0x1e98e0
void __stdcall game_engine_build_statistics_update(void *state, long mask_address, void *data)
{
	void *const *state_reference = &state;
	const long *mask_reference = &mask_address;
	void *const *data_reference = &data;
	s_object_values *table = (s_object_values *)*state_reference;
	s_object_values_packet *packet = (s_object_values_packet *)*data_reference;
	dword *mask = (dword *)*mask_reference;
	dword changed = 0;
	for (long i = 0; i < 16; i++)
	{
		dword selected = 1u << i;
		if (selected & *mask)
		{
			if (!update_value_row(packet->values[i], table->values[i]))
				changed |= selected;
			else
				changed &= ~selected;
		}
	}
	short const *source = table->team_values[0] + 2;
	for (long team = 0; team < 8; source += 9, team++)
	{
		if (*mask & (1 << (team + 16)))
		{
			short *destination = packet->team_values[team] + 8;
			bool same = true;
			if (destination[-8] != source[-2]) { destination[-8] = source[-2]; same = false; }
			if (destination[-7] != source[-1]) { destination[-7] = source[-1]; same = false; }
			if (destination[-6] != source[0]) { destination[-6] = source[0]; same = false; }
			if (destination[-5] != source[1]) { destination[-5] = source[1]; same = false; }
			if (destination[-4] != source[2]) { destination[-4] = source[2]; same = false; }
			if (destination[-3] != source[3]) { destination[-3] = source[3]; same = false; }
			if (destination[-2] != source[4]) { destination[-2] = source[4]; same = false; }
			if (destination[-1] != source[5]) { destination[-1] = source[5]; same = false; }
			if (destination[0] != source[6]) { destination[0] = source[6]; same = false; }
			if (!same) changed |= 1 << (team + 16);
			else changed &= ~(1 << (team + 16));
		}
	}
	*mask = changed;
}

void player_betrayal_record_kill(long player_index);
void player_betrayal_record_assist(long player_index);

// When a local player's betrayal or betrayal assist count rises, the game reports each
// incident separately, even if several arrive in one update.
// @retail 0x1e9ad0
bool __stdcall game_engine_apply_statistics_update(void *state, long mask, void *data)
{
	s_object_values *table = (s_object_values *)state;
	s_object_values_packet *packet = (s_object_values_packet *)data;
	for (long i = 0; i < 16; i++)
	{
		short *row = table->values[i];
		if (mask & (1 << i))
		{
			for (long column = 0; column < 9; column++)
			{
				if (column == 5 || column == 8)
				{
					long count = packet->values[i][column] - row[column];
					if (count > 0)
					{
						long player_index = NONE;
						if (datum_get_absolute_inlined(g_player_records, i))
							player_index = data_datum_index(g_player_records, i);
						if (player_index != NONE)
						{
							byte *player = NULL;
							long index = player_index & 0xffff;
							if (index < g_player_records->high_water_index)
							{
								byte *entry = g_player_records->data + index * g_player_records->size;
								if (*(short *)entry && *(short *)entry == player_index >> 16)
									player = entry;
							}
							if (player && *(short *)(player + 0x28) != NONE)
							{
								do
								{
									if (column == 8)
										player_betrayal_record_assist(player_index);
									else
										player_betrayal_record_kill(player_index);
								} while (--count);
							}
						}
					}
				}
				row[column] = packet->values[i][column];
			}
		}
	}
	for (long team = 0; team < 8; team++)
	{
		if (mask & (1 << (team + 16)))
		{
			short *destination = &table->team_values[team][0];
			for (long column = 0; column < 9; column++)
				destination[column] = packet->team_values[team][column];
		}
	}
	return true;
}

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
	char text[0x100];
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
	g_loading_progress_state.text[0xff] = 0;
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
void game_engine_swap_player_statistics(long first, s_object_values *table, long second)
{
	long const *second_reference = &second;
	short temporary[14];
	if (g_current_game_options->mode != 4)
	{
		memcpy(temporary, table->values[first], sizeof(temporary));
		memcpy(table->values[first], table->values[*second_reference], sizeof(temporary));
		memcpy(table->values[*second_reference], temporary, sizeof(temporary));
		if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
			simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << first);
		if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
			simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << *second_reference);
	}
}

/* Each entry gives the alternate row for a friendly team. A value of -1 means there is none. */
const unsigned short g_game_friendly_modifier_table[35] =
{
	4, 5, 6, 7, -1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1
};

// Friendly teams in the campaign use their alternate row at the selected difficulty.
// Without an alternate they use the original row at Normal difficulty.
// @retail 0x1e9720
real game_get_allegiance_modifier(short kind, short team)
{
	short difficulty;
	if (g_current_game_options->state == 1)
		difficulty = g_current_game_options->difficulty;
	else
		difficulty = 1;
	if (g_current_game_options->state == 2)
	{
		difficulty = 1;
	}
	else if (g_current_game_options->state == 1 && !team_is_enemy(1, team))
	{
		// Both row indices stay 16 bits wide to match the original code.
		short alternate = g_game_friendly_modifier_table[(short)kind];
		if ((short)alternate == NONE)
			difficulty = 1;
		else
			kind = alternate;
	}
	return game_lookup_difficulty_modifier(difficulty, (short)kind);
}

void player_betrayal_record_assist(long player_index);
void game_engine_record_betrayer(long player_index, long spectated_player_index);

struct s_counted_player
{
	byte field_0[0x28];
	short local_index;
	byte field_2a[0x21c - 0x2a];
};

// The victim's prompt names the first teammate recorded. An assist can fill that slot
// because the game processes assists before it records the death.
// @retail 0x1ea880
void game_engine_record_betrayal_assist(long victim_index, long player_index, s_object_values *table)
{
	s_object_values *const *table_reference = &table;
	if (player_index != NONE && victim_index != player_index)
	{
		long index = player_index & 0xffff;
		if (((s_counted_player *)g_player_records->data)[index].local_index != NONE)
			player_betrayal_record_assist(player_index);
		game_engine_record_betrayer(victim_index, player_index);
		short *entry = &(*table_reference)->values[index][8];
		long value = *entry + 1;
		if (value < -30000)
			value = -30000;
		else if (value > 30000)
			value = 30000;
		*entry = (short)value;
		if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
			simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << index);
	}
}

struct s_statborg;
void game_results_set_statistic(long index, long team, long counter, long value);

struct s_request_screen_bounds
{
	short top, left, bottom, right;
};

void player_hint_build_quad(s_request_screen_bounds const *bounds, point2f *points, long first);

struct s_bitmap_data;
struct D3DTexture;
struct s_widget_quad;
struct s_float_rect;
D3DTexture *bitmap_predict_texture(s_bitmap_data *bitmap);
void interface_render_textured_widget(s_widget_quad const *quad, s_float_rect const *coordinates,
	long bitmap_index, long sequence, long color);

// The local player's HUD style selects the panel textures. An unset color or bitmap allows
// text alone. If a configured texture is unavailable, the caller skips the text too.
// @retail 0x1e9140
bool __stdcall player_hint_draw_background(s_request_screen_bounds const *bounds)
{
	byte *definition = (byte *)g_hud_tag_settings;
	long color = *(long *)(definition + 0x444);
	bool result = true;
	long diagonal, corner, edge, center;
	bool alternate = false;
	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];
		if (player_index != NONE)
		{
			byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
			alternate = player[0x88] == 1 || player[0x88] == 3;
		}
	}
	if (alternate)
	{
		corner = *(long *)(definition + 0x47c);
		diagonal = *(long *)(definition + 0x46c);
		edge = *(long *)(definition + 0x474);
		center = *(long *)(definition + 0x484);
	}
	else
	{
		corner = *(long *)(definition + 0x45c);
		diagonal = *(long *)(definition + 0x44c);
		edge = *(long *)(definition + 0x454);
		center = *(long *)(definition + 0x464);
	}
	if (color != NONE && corner != NONE && diagonal != NONE && edge != NONE && center != NONE)
	{
		s_bitmap_data *corner_bitmap = *(s_bitmap_data **)(g_tag_instances[corner & 0xffff].bytes + 0x48);
		s_bitmap_data *diagonal_bitmap = *(s_bitmap_data **)(g_tag_instances[diagonal & 0xffff].bytes + 0x48);
		s_bitmap_data *edge_bitmap = *(s_bitmap_data **)(g_tag_instances[edge & 0xffff].bytes + 0x48);
		s_bitmap_data *center_bitmap = *(s_bitmap_data **)(g_tag_instances[center & 0xffff].bytes + 0x48);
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
			s_request_screen_bounds inner;
			inner.left = bounds->left + 8;
			inner.top = bounds->top + 8;
			inner.right = bounds->right - 8;
			inner.bottom = bounds->bottom - 8;
			inner.left += g_render_view_storage.camera.left;
			inner.right += g_render_view_storage.camera.left;
			inner.bottom += g_render_view_storage.camera.top;
			inner.top += g_render_view_storage.camera.top;
			s_request_screen_bounds piece = inner;
			real coordinates[4];
			coordinates[0] = 0.0f;
			coordinates[1] = 1.0f;
			coordinates[2] = 0.0f;
			coordinates[3] = 1.0f;
			point2f points[4];
			player_hint_build_quad(&piece, points, 0);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, center, 0, color);
			short top = inner.top - 10;
			piece.top = top;
			piece.left = inner.left;
			piece.right = inner.right;
			piece.bottom = inner.top;
			player_hint_build_quad(&piece, points, 0);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, edge, 0, color);
			piece.top = inner.bottom;
			short bottom = inner.bottom + 10;
			piece.bottom = bottom;
			piece.left = inner.left;
			piece.right = inner.right;
			player_hint_build_quad(&piece, points, 2);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, edge, 0, color);
			short left = inner.left - 10;
			piece.left = left;
			piece.bottom = inner.bottom;
			piece.top = inner.top;
			piece.right = inner.left;
			player_hint_build_quad(&piece, points, 1);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, edge, 0, color);
			short right = inner.right + 10;
			piece.right = right;
			piece.bottom = inner.bottom;
			piece.left = inner.right;
			piece.top = inner.top;
			player_hint_build_quad(&piece, points, 3);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, edge, 0, color);
			piece.left = left;
			piece.top = top;
			piece.right = inner.left;
			piece.bottom = inner.top;
			player_hint_build_quad(&piece, points, 0);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, corner, 0, color);
			piece.top = inner.bottom;
			piece.right = right;
			piece.bottom = bottom;
			piece.left = inner.right;
			player_hint_build_quad(&piece, points, 2);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, corner, 0, color);
			piece.left = inner.right;
			piece.top = top;
			piece.right = right;
			piece.bottom = inner.top;
			player_hint_build_quad(&piece, points, 0);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, diagonal, 0, color);
			piece.left = left;
			piece.top = inner.bottom;
			piece.bottom = bottom;
			piece.right = inner.left;
			player_hint_build_quad(&piece, points, 2);
			interface_render_textured_widget((s_widget_quad const *)points, (s_float_rect const *)coordinates, diagonal, 0, color);
		}
	}
	return result;
}

// Team statistics use the same limits as player statistics. The optional results counter
// receives the team's new total after the limit is applied.
// @retail 0x1e9df0
void game_engine_add_team_statistic(long team, s_statborg *statistics, long field, long counter, short volatile delta)
{
 short *entry = &((s_object_values *)statistics)->team_values[team][field];
 long value = *entry + delta;
 if (value < -30000)
  value = -30000;
 else if (value > 30000)
  value = 30000;
 *entry = (short)value;
 if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
  simulation_entity_mark_changed(g_multiplayer_match_state->statborg_entity_index, 1 << (team + 16));
 if (counter != NONE)
  game_results_set_statistic(NONE, team, counter, *entry);
}

#include "real_math_types.h"
#include "render_view_records.h"
#include <wchar.h>
struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;
struct s_player_request_globals;
extern s_player_request_globals *g_player_request_globals;
struct s_default_color_view;
extern s_default_color_view *g_color_argb_black;
#include "interface_draw_inputs.h"
extern long g_render_player_view_count;
void hud_get_message_text(long string_handle, word *buffer);
void localized_text_copy(long tag_index, long string_handle, word *buffer);
void parse_text_substitutions(word *string, long maximum_length);
bool game_engine_has_betrayal_prompt(long player_index, long *spectated_player_index);
bool player_can_boot_betrayer(long player_index);
bool new_hud_is_alternate_style(long local_player_index);
void text_set_style(long font, long style, long justification, dword flags, color4f const *color, color4f const *field_24);
void text_set_color(color4f const *color);
void text_measure_string(word const *text, short_rectangle2d const *bounds, short_rectangle2d *a, short_rectangle2d *b, real scale);
long player_hint_get_string_id(long index);
struct s_player_hint_definition;
s_player_hint_definition *player_hint_get_definition(long index);
class c_text_string
{
public:
 void text_draw_string_keep_states(short_rectangle2d const *bounds, real scale) const;
};

/* Text outside the four local player views stays fully opaque. */
PRIVATE inline real player_hint_get_view_alpha(long index)
{
 real result;
 if (index >= 0 && index < 4)
  result = g_interface_draw_inputs.user_values[index];
 else
  result = 1.0f;
 return result;
}

struct s_player_hint_transition
{
 short state;
 short ticks;
};

/* Each local player has a 0x1b0-byte block in g_player_request_globals. The current hint's
   elapsed time counts game ticks. */
struct s_player_hint_display_state
{
 s_player_hint_transition transitions[32];
 long current;
 long time;
 byte unknown088[0x1b0 - 0x88];
};
typedef char assert_local_player_state_1e6fe0_size[(sizeof(s_player_hint_display_state) == 0x1b0) ? 1 : -1];

// The center of the player's view holds one message. A betrayal prompt takes priority over
// a scripted message, which in turn takes priority over the active hint.
// @retail 0x1e6fe0
void player_hint_draw(long local_player_index)
{
 byte *globals = (byte *)g_player_request_globals;
 if (!globals[0x6c5])
  return;
 word text[256];
 word temporary[256];
 text[0] = 0;
 bool spectating = false;
 if (local_player_index != NONE)
 {
  long player_index = g_local_player_assignments->entries[local_player_index];
  long spectated_player;
  if (player_index != NONE && game_engine_has_betrayal_prompt(player_index, &spectated_player))
  {
   *(long *)((byte *)g_new_hud_state + 0x1b8) = spectated_player;
   temporary[0] = 0;
   if (player_can_boot_betrayer(player_index))
    hud_get_message_text(*(long *)((byte *)g_hud_tag_settings + 0x438), temporary);
   else
    hud_get_message_text(*(long *)((byte *)g_hud_tag_settings + 0x43c), temporary);
   wcsncpy((wchar_t *)text, (wchar_t const *)temporary, 255);
   text[255] = 0;
   parse_text_substitutions(text, 256);
   *(long *)((byte *)g_new_hud_state + 0x1b8) = NONE;
   spectating = true;
  }
 }
 if (!spectating)
 {
  long string_handle;
  if (globals[0x6c4] && *(long *)(globals + 0x6c0) != 0 && *(long *)(globals + 0x6c0) != NONE)
   string_handle = *(long *)(globals + 0x6c0);
  else
  {
   s_player_hint_display_state *players = (s_player_hint_display_state *)globals;
   long index = players[local_player_index].current;
   s_player_hint_display_state *state = &players[local_player_index];
   if (index == NONE)
    return;
   s_player_hint_transition *transition = &players[local_player_index].transitions[index];
   // A hint stays visible while active (2) and during its grace period (3).
   if (transition->state != 2 && transition->state != 3)
    return;
   byte *entry = (byte *)player_hint_get_definition(index);
   if (!entry)
    return;
   // The display limit is in seconds. Zero leaves the hint visible for its entire active period.
   word delay = *(word *)(entry + 4);
   if (delay && g_game_time_globals->ticks_per_second * delay <= state->time)
    return;
   string_handle = player_hint_get_string_id(state->current);
  }
  temporary[0] = 0;
  if (g_hud_tag_settings && g_hud_tag_settings->string_list != NONE)
   localized_text_copy(g_hud_tag_settings->string_list, string_handle, temporary);
  wcsncpy((wchar_t *)text, (wchar_t const *)temporary, 255);
  text[255] = 0;
  parse_text_substitutions(text, 256);
 }
 if (!text[0])
  return;
 color4f default_color = *(color4f const *)g_color_argb_black;
 long font = g_render_player_view_count <= 1 ? 6 : 5;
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
 text_set_style(font, NONE, 2, 0, &color, &default_color);
 text_set_color(&color);
 short_rectangle2d limits;
 limits.left = -32768; limits.top = -32768; limits.right = 32767; limits.bottom = 32767;
 short_rectangle2d bounds, measured;
 text_measure_string(text, &limits, &bounds, &measured, 1.0f);
 long center_x = (g_render_view_storage.camera.outer.left + g_render_view_storage.camera.outer.right) / 2 - g_render_view_storage.camera.left;
 long center_y = (g_render_view_storage.camera.outer.top + g_render_view_storage.camera.outer.bottom) / 2 - g_render_view_storage.camera.top;
 long half_width = (short)(bounds.right - bounds.left) / 2 + 5;
 long half_height = (short)(bounds.bottom - bounds.top) / 2 + 1;
 limits.left = (short)(center_x - half_width);
 limits.top = (short)(center_y - half_height);
 limits.right = (short)(center_x + half_width);
 limits.bottom = (short)(center_y + half_height);
 if (player_hint_draw_background((s_request_screen_bounds const *)&limits))
  text_draw_string(&limits, (word const *)text, NULL, NULL, 0, 1.0f, 0, NULL);
}

/* The starting corner rotates the same texture to fit different sides of the hint panel.
   The point pointers match the original's code. */
// @retail 0x1e90b0
void player_hint_build_quad(const s_request_screen_bounds *bounds, point2f *points, long first)
{
	real left = (real)bounds->left;
	real right = (real)bounds->right;
	real top = (real)bounds->top;
	real bottom = (real)bounds->bottom;
	point2f *point = &points[first % 4];
	point->x = left;
	point->y = top;
	point = &points[(first + 1) % 4];
	point->x = right;
	point->y = top;
	point = &points[(first + 2) % 4];
	point->x = right;
	point->y = bottom;
	point = &points[(first + 3) % 4];
	point->x = left;
	point->y = bottom;
}

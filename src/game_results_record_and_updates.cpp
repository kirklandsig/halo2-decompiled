// @flags /O2 /Ob1 /Gr
/* The results of a multiplayer game: starting them, keeping them up to date and closing them, and the
   updates in which the host sends the changes to the other machines. Start at game_results_start, at the end.
   The game loop calls game_results_update each running tick. game_results_build_update compares snapshots.
   A snapshot holds the results at one tick. The simulation watcher tracks which machines are in the game.
   The statistic table below sets both the limits on each counter and the bits used to send it.
   game_results_list_players_and_teams sorts the final standings for display.
   The event recorder also uses player_get_body_position here to locate players for kills and objective events. */

#include "base_definitions.h"
#include "globals.h"
#include "bitstream.h"
#include "game_results_snapshot.h"
#include "game_results_record_and_updates.h"
#include "online_session_and_ratings.h"
#include "online_storage.h"
#include "postgame_statistics.h"
#include "game_engine_standings.h"
#include "simulation_session_tracking.h"
#include "simulation_entity_create.h"
#include "game_engine_statistics_access.h"
#include "matchmaking_hopper_list.h"
#include "unicode_strings.h"
#include "game_loop.h"
#include "game_variant_validation.h"
#include "simulation_view_records.h"
#include "simulation_world_and_updates.h"
#include "session_channel_observer.h"
#include "network_session_records.h"
#include "player_datum.h"
#include "player_lifecycle.h"
#include "array_sort.h"
#include "online_round_state.h"
#include "game_engine_shared_rules.h"
#include "matchmaking_hopper.h"
#include "layout_checks.h"
#include "value_limits.h"
#include <string.h>
#include <time.h>

enum
{
	k_result_time_bits = k_stream_dword_bits,
	k_result_standing_bits = 5,
	k_result_score_bits = 16,
	k_result_score_mask = 0xffff,
	k_result_score_sign_bit = 0x8000,
	k_result_machine_address_bits = sizeof(s_machine_address) * k_stream_bits_per_byte,
	k_no_result_machine = 0xff,
	k_no_result_standing = 0xff,
	k_pair_copy_passes = 2,

	// Each team spans three rows in the short array used to store its level.
	k_team_row_columns = 4,
	k_rows_per_team = sizeof(s_game_results_team_entry) / (k_team_row_columns * sizeof(short)),
	k_team_level_column = offsetof(s_game_results_team_entry, matchmaking_level) / sizeof(short)
};

// Skip the flag word before the counters of each damage category in a snapshot.
#define RESULT_DAMAGE_COUNTER(category) \
	((long)s_game_results_snapshot::k_damage_counter_offset + (category) * (long)s_game_results_snapshot::k_damage_counter_stride)

// Reads observer->channels[index].state. Byte addressing keeps the original indexed load
// when the connection check is inlined.
#define RESULTS_CHANNEL_STATE(observer, index) \
	(*(long *)((byte *)(observer) + (index) * (long)sizeof(s_network_observer_channel) \
		+ (long)offsetof(s_network_observer, channels) + (long)offsetof(s_network_observer_channel, state)))

#define k_result_score_sign_extension 0xffff0000

// Each row gives the name, an unidentified field, the allowed range and the bit count on the wire.
// Players and teams share the first set of counters.
s_counter_bits g_game_results_statistic_table[k_results_range_count] =
{
	{ "games-played", 0, 0, 1, 1 },
	{ "games-quit", 0, 0, 1, 1 },
	{ "games-disconnected", 0, 0, 1, 1 },
	{ "games-completed", 0, 0, 1, 1 },
	{ "games-won", 0, 0, 1, 1 },
	{ "games-tied", 0, 0, 1, 1 },
	{ "rounds-won", 0, 0, 32, 6 },
	{ "kills", 0, 0, 1023, 10 },
	{ "assists", 0, 0, 1023, 10 },
	{ "deaths", 0, 0, 1023, 10 },
	{ "betrayals", 0, 0, 1023, 10 },
	{ "suicides", 0, 0, 1023, 10 },
	{ "most-kills-in-a-row", 0, 0, 255, 8 },
	{ "seconds-alive", 0, 0, 32767, 15 },
	{ "ctf-flag-scores", 0, 0, 1023, 10 },
	{ "ctf-flag-grabs", 0, 0, 1023, 10 },
	{ "ctf-flag-carrier-kills", 0, 0, 1023, 10 },
	{ "ctf-flag-returns", 0, 0, 1023, 10 },
	{ "ctf-bomb-scores", 0, 0, 1023, 10 },
	{ "ctf-bomb-plants", 0, 0, 1023, 10 },
	{ "ctf-bomb-carrier-kills", 0, 0, 1023, 10 },
	{ "ctf-bomb-grabs", 0, 0, 1023, 10 },
	{ "ctf-bomb-returns", 0, 0, 1023, 10 },
	// Counter 23 adds one per possession interval and another for a successful carrier point.
	// In team games the team gets both increments and also records changes to its score here.
	{ "oddball-time-with-ball", 0, 0, 32767, 15 },
	{ "oddball-unused", 0, 0, 1023, 10 },
	{ "oddball-kills-as-carrier", 0, 0, 32767, 15 },
	{ "oddball-ball-carrier-kills", 0, 0, 1023, 10 },
	// Despite their labels, the next two counters record kills from the hill and kills of hill occupants.
	{ "king-time-on-hill", 0, 0, 32767, 15 },
	{ "king-total-control-time", 0, 0, 32767, 15 },
	{ "king-unused", 0, 0, 1023, 10 },
	{ "king-unused", 0, 0, 32767, 15 },
	{ "unused", 0, 0, 1023, 10 },
	{ "unused", 1, 0, 32767, 15 },
	{ "unused", 1, 0, 32767, 15 },
	{ "unused", 0, 0, 1023, 10 },
	{ "unused", 0, 0, 1023, 10 },
	{ "unused", 0, 0, 1023, 10 },
	{ "unused", 2, 0, 1023, 10 },
	{ "juggernaut-kills", 0, 0, 1023, 10 },
	{ "juggernaut-kills-as-juggernaut", 0, 0, 1023, 10 },
	{ "juggernaut-total-control-time", 0, 0, 32767, 15 },
	{ "juggernaut-unused", 0, 0, 1023, 10 },
	{ "juggernaut-unused", 2, 0, 32767, 15 },
	{ "territories-taken", 0, 0, 1023, 10 },
	{ "territories-lost", 0, 0, 1023, 10 },

	// Each damage category has its own set of these counters.
	{ "damage-kills", 0, 0, 1023, 10 },
	{ "damage-deaths", 0, 0, 1023, 10 },
	{ "damage-betrayals", 0, 0, 1023, 10 },
	{ "damage-suicides", 0, 0, 1023, 10 },
	{ "damage-shots-fire", 0, 0, 32767, 15 },
	{ "damage-shots-hit", 0, 0, 32767, 15 },
	{ "damage-headshots", 0, 0, 32767, 15 },

	// Kills and deaths by player pair, including team kills and suicides.
	{ "player-vs-player-kills", 0, 0, 1023, 10 },
	{ "player-vs-player-deaths", 0, 0, 1023, 10 },

	// Medal counts in e_game_medal order. The game never awards medals 10 and 23.
	{ "medeal-multiple-kill-2", 0, 0, 1023, 10 },
	{ "medeal-multiple-kill-3", 0, 0, 1023, 10 },
	{ "medeal-multiple-kill-4", 0, 0, 1023, 10 },
	{ "medeal-multiple-kill-5", 0, 0, 1023, 10 },
	{ "medeal-multiple-kill-6", 0, 0, 1023, 10 },
	{ "medeal-multiple-kill-7-or-more", 0, 0, 1023, 10 },
	{ "medeal-sniper-kill", 0, 0, 1023, 10 },
	{ "medeal-collision-kill", 0, 0, 1023, 10 },
	{ "medeal-bash-kill", 0, 0, 1023, 10 },
	{ "medeal-stealth-kill", 0, 0, 1023, 10 },
	{ "medeal-killed-vehicle", 0, 0, 1023, 10 },  // Medal slot 10.
	{ "medeal-boarded-vehicle", 0, 0, 1023, 10 },
	{ "medeal-grenade-stick", 0, 0, 1023, 10 },
	{ "medeal-5-kills-in-a-row", 0, 0, 1023, 10 },
	{ "medeal-10-kills-in-a-row", 0, 0, 1023, 10 },
	{ "medeal-15-kills-in-a-row", 0, 0, 1023, 10 },
	{ "medeal-20-kills-in-a-row", 0, 0, 1023, 10 },
	{ "medeal-25-kills-in-a-row", 0, 0, 1023, 10 },
	{ "ctf-flag-grab", 0, 0, 1023, 10 },
	{ "ctf-flag-carrier-kill", 0, 0, 1023, 10 },
	{ "ctf-flag-returned", 0, 0, 1023, 10 },
	{ "ctf-bomb-planted", 0, 0, 1023, 10 },
	{ "ctf-bomb-carrier-kill", 0, 0, 1023, 10 },
	{ "ctf-bomb-defused", 0, 0, 1023, 10 },  // Medal slot 23.
	{ "unused1", 0, 0, 1023, 10 },
	{ "unused2", 0, 0, 1023, 10 },
	{ "unused3", 0, 0, 1023, 10 },
	{ "unused4", 0, 0, 1023, 10 },
	{ "unused5", 0, 0, 1023, 10 },
	{ "unused6", 0, 0, 1023, 10 },
	{ "unused7", 0, 0, 1023, 10 },
	{ "unused8", 0, 0, 1023, 10 }
};

// Adds to a statistic for a player, a team or both, within the limits of that statistic.
// Pass a player slot from 0 through 15 without the high bits of the player index.
// Pass -1 to leave the player or team out. Does nothing while recording is disabled or locked.
// Add, set and peek index the counters as one long row. The player counter is
// player_counters[player_slot][statistic_index]. The team counter is
// team_counters[team_index][statistic_index].
// @retail 0x001967d0
void game_results_add_statistic(long player_slot, long team_index, long statistic_index, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long minimum = g_game_results_statistic_table[statistic_index].minimum;
		long maximum = g_game_results_statistic_table[statistic_index].maximum;
		if (player_slot != NONE)
		{
			s_game_results_counter *counter =
				&g_game_results.counters.all[player_slot * (long)k_results_player_stride + statistic_index];
			counter->value = PIN(counter->value + delta, minimum, maximum);
		}
		if (team_index != NONE)
		{
			s_game_results_counter *counter =
				&g_game_results.counters.team_counters[0][team_index * (long)k_results_statistic_count + statistic_index];
			counter->value = PIN(counter->value + delta, minimum, maximum);
		}
	}
}

// Sets a statistic for a player, a team or both, within the limits of that statistic.
// Pass a player slot from 0 through 15 without the high bits of the player index.
// Pass -1 to leave the player or team out. Does nothing while recording is disabled or locked.
// @retail 0x001968b0
void game_results_set_statistic(long player_slot, long team_index, long statistic_index, long value)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long minimum = g_game_results_statistic_table[statistic_index].minimum;
		long maximum = g_game_results_statistic_table[statistic_index].maximum;
		if (player_slot != NONE)
		{
			s_game_results_counter *counter =
				&g_game_results.counters.all[player_slot * (long)k_results_player_stride + statistic_index];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
		if (team_index != NONE)
		{
			s_game_results_counter *counter =
				&g_game_results.counters.team_counters[0][team_index * (long)k_results_statistic_count + statistic_index];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
	}
}

// Reads a player or team statistic even before the results are final.
// Pass a player slot from 0 through 15 without the high bits of the player index.
// Pass -1 to leave the player or team out. The team takes precedence if both are given.
// Unlike add, set and get, this takes the statistic before the team.
// @retail 0x00196960
long game_results_peek_statistic(long player_slot, long statistic_index, long team_index)
{
	long result = NONE;
	if (player_slot != NONE)
		result = g_game_results.counters.all[player_slot * (long)k_results_player_stride + statistic_index].value;
	if (team_index != NONE)
		result = g_game_results.counters.team_counters[0][team_index * (long)k_results_statistic_count + statistic_index].value;
	return result;
}

// Copies match times, players, teams, statistics and machines into a snapshot for comparison and transmission.
// @retail 0x00197360
void game_results_take_snapshot(s_game_results_snapshot *record)
{
	memset(record, 0, sizeof(*record));
	record->has_start_time = g_game_results_began_at.flag;
	if (record->has_start_time)
		record->start_time = g_game_results_began_at.value;
	byte has_end_time = g_game_results_ended_at.flag;
	record->has_end_time = has_end_time;
	if (has_end_time)
		record->end_time = g_game_results_ended_at.value;
	record->is_final = g_game_results.final;
	memcpy(record->players, game_results_get_player_view(0), sizeof(record->players));
	// Player totals, head-to-head counts and team totals form one contiguous block.
	// In the snapshot, groups holds the player rows and counters holds the team rows.
	memcpy(record->groups, &g_game_results.counters, sizeof(g_game_results.counters));
	memcpy(record->entries, g_game_results.teams, sizeof(record->entries));
	memcpy(record->addresses, g_game_results.addresses, sizeof(record->addresses));
}

// Writes each counter's change bit and, if set, the value above its minimum in the allotted number of bits.
// @retail 0x00197480
void game_results_counters_encode(s_bitstream *stream, s_game_results_counter *counters, long count, s_counter_bits *ranges)
{
	long i;
	for (i = 0; i < count; i++)
	{
		stream_write_bit(stream, counters[i].has_new_value);
		if (counters[i].has_new_value)
		{
			long above_minimum = counters[i].value - ranges[i].minimum;
			stream_write_checked(stream, above_minimum, ranges[i].bits);
		}
	}
}

// Reads changed counters and returns true if none exceeds its maximum.
// Check for stream overflow separately.
// @retail 0x00197590
bool game_results_counters_decode(s_bitstream *stream, s_game_results_counter *counters, long count, s_counter_bits *ranges)
{
	bool result = true;
	long i;
	for (i = 0; i < count; i++)
	{
		counters[i].has_new_value = stream_read_bit(stream);
		if (counters[i].has_new_value)
		{
			long value = bitstream_read_number(stream, ranges[i].bits) + ranges[i].minimum;
			result = result && value <= ranges[i].maximum;
			counters[i].value = value;
		}
	}
	return result;
}

// Writes a game results update to the bit stream. Partial updates add one to the standing so zero can represent
// a missing standing. Full updates copy the standing unchanged.
// The message callbacks pass the update as void *. The update functions walk each four-by-four
// player, team and machine array as a single row of 16 slots, as in the original.
// @retail 0x197680
void game_results_update_encode(s_bitstream *stream, void *results)
{
	s_game_results_update *update = (s_game_results_update *)results;
	long i;
	long j;

	stream_write_bit(stream, update->has_start_time);
	if (update->has_start_time)
		bitstream_write_buffer(stream, &update->start_time, k_result_time_bits);
	stream_write_bit(stream, update->is_final);
	if (update->is_final)
		bitstream_write_buffer(stream, &update->end_time, k_result_time_bits);

	// Send a full player only when activity and standing are insufficient.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_game_results_player_update *player_update = &update->players[0][i];

		stream_write_bit(stream, player_update->changed);
		if (player_update->changed)
		{
			stream_write_bit(stream, player_update->full);
			if (player_update->full)
			{
				bitstream_write_buffer(stream, &player_update->view, sizeof(player_update->view) * k_stream_bits_per_byte);
			}
			else
			{
				stream_write_bit(stream, player_update->view.active);
				stream_write_checked(stream, player_update->view.standing + 1, k_result_standing_bits);
			}
		}
	}

	// A short team update also carries its score.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_entry_update *team_update = &update->entries[0][i];

		stream_write_bit(stream, team_update->changed);
		if (team_update->changed)
		{
			stream_write_bit(stream, team_update->full);
			if (team_update->full)
			{
				bitstream_write_buffer(stream, &team_update->entry, sizeof(team_update->entry) * k_stream_bits_per_byte);
			}
			else
			{
				stream_write_bit(stream, team_update->entry.active);
				stream_write_checked(stream, (char)team_update->entry.standing + 1, k_result_standing_bits);
				bitstream_write_number(stream, team_update->entry.score & k_result_score_mask, k_result_score_bits);
			}
		}
	}

	// Send statistics, medals and damage counts separately for each player.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_counter_group_update *group = &update->groups[i];

		stream_write_bit(stream, group->has_statistic_changes);
		if (group->has_statistic_changes)
			game_results_counters_encode(stream, group->statistics, k_results_statistic_count,
				g_game_results_statistic_table);
		stream_write_bit(stream, group->has_medal_changes);
		if (group->has_medal_changes)
			game_results_counters_encode(stream, group->medals, k_game_medal_count,
				&g_game_results_statistic_table[k_first_medal_range]);
		for (j = 0; j < (long)k_results_damage_categories; j++)
		{
			stream_write_bit(stream, group->entries[j].flag);
			if (group->entries[j].flag)
				game_results_counters_encode(stream, group->entries[j].counters, k_results_category_statistics,
					&g_game_results_statistic_table[k_first_damage_range]);
		}
	}

	// Report kills and deaths for each ordered pair of players.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		for (j = 0; j < (long)k_results_slot_count; j++)
		{
			s_pair_update *pair = &update->pairs[i][j];

			stream_write_bit(stream, pair->flag);
			if (pair->flag)
				game_results_counters_encode(stream, pair->counters, k_results_pair_statistics,
					&g_game_results_statistic_table[k_first_pair_range]);
		}
	}

	// Team totals use the same ranges as player statistics.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_counters_update *counters = &update->counters[i];

		stream_write_bit(stream, counters->flag);
		if (counters->flag)
			game_results_counters_encode(stream, counters->counters, k_results_statistic_count,
				g_game_results_statistic_table);
	}

	// Send the initial host flag before the current host flag for each changed machine.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_address_update *machine_update = &update->addresses[0][i];

		stream_write_bit(stream, machine_update->flag);
		if (machine_update->flag)
		{
			bitstream_write_buffer(stream, machine_update->address.hardware_address, k_result_machine_address_bits);
			stream_write_bit(stream, machine_update->address.used);
			stream_write_bit(stream, machine_update->address.connected);
			stream_write_bit(stream, machine_update->address.was_initial_host);
			stream_write_bit(stream, machine_update->address.is_host);
			stream_write_bit(stream, machine_update->address.extra_machine_flag);
		}
	}
}

// Sign-extend the team score from its wire representation.
static inline short stream_read_short(s_bitstream *stream)
{
	long value = bitstream_read_number(stream, k_result_score_bits);

	if (value & k_result_score_sign_bit)
		value |= k_result_score_sign_extension;
	return (short)value;
}

/* Decodes a results update. Returns true if no counter exceeds its maximum
   and the stream has enough data and no error. */
// @retail 0x197d80
byte game_results_update_decode(s_bitstream *stream, void *results)
{
	s_game_results_update *update = (s_game_results_update *)results;
	bool success = true;
	long i;
	long j;

	// Only final results carry the end time.
	memset(update, 0, sizeof(*update));
	update->has_start_time = bitstream_read_flag(stream);
	if (update->has_start_time)
		bitstream_read_buffer(stream, &update->start_time, k_result_time_bits);
	update->is_final = bitstream_read_flag(stream);
	if (update->is_final)
		bitstream_read_buffer(stream, &update->end_time, k_result_time_bits);

	// Read either a full player or a change to activity and standing.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_game_results_player_update *player_update = &update->players[0][i];

		player_update->changed = stream_read_bit(stream);
		if (player_update->changed)
		{
			player_update->full = stream_read_bit(stream);
			if (player_update->full)
			{
				bitstream_read_buffer(stream, &player_update->view, sizeof(player_update->view) * k_stream_bits_per_byte);
			}
			else
			{
				player_update->view.active = stream_read_bit(stream);
				player_update->view.standing = (char)bitstream_read_number(stream, k_result_standing_bits) - 1;
			}
		}
	}

	// A short team update carries a signed score and uses zero for a missing standing.
	// A full entry keeps the original standing byte, including 0xff for a missing standing.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_entry_update *team_update = &update->entries[0][i];

		team_update->changed = stream_read_bit(stream);
		if (team_update->changed)
		{
			team_update->full = stream_read_bit(stream);
			if (team_update->full)
			{
				bitstream_read_buffer(stream, &team_update->entry, sizeof(team_update->entry) * k_stream_bits_per_byte);
			}
			else
			{
				team_update->entry.active = stream_read_bit(stream);
				team_update->entry.standing = (char)bitstream_read_number(stream, k_result_standing_bits) - 1;
				team_update->entry.score = stream_read_short(stream);
			}
		}
	}

	// If a counter exceeds its maximum, finish reading the list without further checks.
	// Skip later lists but still read their flags, which can consume counter data. The update fails.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_counter_group_update *group = &update->groups[i];

		group->has_statistic_changes = stream_read_bit(stream);
		if (group->has_statistic_changes)
			success = success && game_results_counters_decode(stream, group->statistics, k_results_statistic_count,
				g_game_results_statistic_table);
		group->has_medal_changes = stream_read_bit(stream);
		if (group->has_medal_changes)
			success = success && game_results_counters_decode(stream, group->medals, k_game_medal_count,
				&g_game_results_statistic_table[k_first_medal_range]);
		for (j = 0; j < (long)k_results_damage_categories; j++)
		{
			group->entries[j].flag = stream_read_bit(stream);
			if (group->entries[j].flag)
				success = success && game_results_counters_decode(stream, group->entries[j].counters,
					k_results_category_statistics,
					&g_game_results_statistic_table[k_first_damage_range]);
		}
	}

	// Read head-to-head results in player order.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		for (j = 0; j < (long)k_results_slot_count; j++)
		{
			s_pair_update *pair = &update->pairs[i][j];

			pair->flag = stream_read_bit(stream);
			if (pair->flag)
				success = success && game_results_counters_decode(stream, pair->counters, k_results_pair_statistics,
					&g_game_results_statistic_table[k_first_pair_range]);
		}
	}

	// Read team totals after all player counters.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_counters_update *counters = &update->counters[i];

		counters->flag = stream_read_bit(stream);
		if (counters->flag)
			success = success && game_results_counters_decode(stream, counters->counters, k_results_statistic_count,
				g_game_results_statistic_table);
	}

	// Read the initial host flag before the current host flag for each changed machine.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_address_update *machine_update = &update->addresses[0][i];

		machine_update->flag = stream_read_bit(stream);
		if (machine_update->flag)
		{
			bitstream_read_buffer(stream, machine_update->address.hardware_address, k_result_machine_address_bits);
			machine_update->address.used = stream_read_bit(stream);
			machine_update->address.connected = stream_read_bit(stream);
			machine_update->address.was_initial_host = stream_read_bit(stream);
			machine_update->address.is_host = stream_read_bit(stream);
			machine_update->address.extra_machine_flag = stream_read_bit(stream);
		}
	}

	return success && !stream_overflowed(stream);
}

// Flags and copies changed counter values. Returns true if any differ.
// Unchanged counters lose their output flags but keep their output values.
// @retail 0x001984e0
bool game_results_counters_find_changes(
	s_game_results_counter *current, long count, s_game_results_counter *previous, s_game_results_counter *changes)
{
	bool changed = false;
	long i;
	for (i = 0; i < count; i++)
	{
		if (current[i].value != previous[i].value)
		{
			changes[i].has_new_value = true;
			changes[i].value = current[i].value;
			changed = true;
		}
		else
		{
			changes[i].has_new_value = false;
		}
	}
	return changed;
}

/* Compares two snapshots to build the host's update. Includes the start time whenever present
   and the end time when final, even if unchanged. Partial records carry the active flag, standing
   and, for teams, score. Other record changes send the whole record. Counters travel separately. */
// @retail 0x198540
void __stdcall game_results_build_update(
	s_game_results_snapshot const *previous, s_game_results_snapshot const *current, s_game_results_update *update)
{
	long i;
	long j;

	// Carry the end time only when the game is over.
	memset(update, 0, sizeof(*update));
	update->has_start_time = current->has_start_time;
	if (update->has_start_time)
		update->start_time = current->start_time;
	update->is_final = current->is_final;
	if (update->is_final)
		update->end_time = current->end_time;

	// Try a partial update against the old player before copying the full record.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_game_results_player_update *player_update = &update->players[0][i];
		s_game_results_player_view const *current_player = &current->players[0][i];
		s_game_results_player_view const *previous_player = &previous->players[0][i];

		if (memcmp(current_player, previous_player, sizeof(*current_player)) != 0)
		{
			s_game_results_player_view partial;

			player_update->changed = true;
			player_update->view.active = current_player->active;
			player_update->view.standing = current_player->standing;
			partial = *previous_player;
			partial.active = current_player->active;
			partial.standing = current_player->standing;
			if (memcmp(&partial, current_player, sizeof(partial)) != 0)
			{
				player_update->view = *current_player;
				player_update->full = true;
			}
		}
		else
		{
			player_update->changed = false;
		}
	}

	// For teams, a score change also fits in a partial update.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_game_results_team_entry const *entry = &current->entries[0][i];
		s_game_results_team_entry const *baseline_entry = &previous->entries[0][i];
		s_entry_update *entry_update = &update->entries[0][i];

		if (memcmp(entry, baseline_entry, sizeof(*entry)) != 0)
		{
			s_game_results_team_entry partial;

			entry_update->changed = true;
			entry_update->entry.active = entry->active;
			entry_update->entry.standing = entry->standing;
			entry_update->entry.score = entry->score;
			partial = *baseline_entry;
			partial.active = entry->active;
			partial.standing = entry->standing;
			partial.score = entry->score;
			if (memcmp(&partial, entry, sizeof(partial)) != 0)
			{
				entry_update->entry = *entry;
				entry_update->full = true;
			}
		}
		else
		{
			entry_update->changed = false;
		}
	}

	// Compare the three groups of player counters independently.
	// The comparison takes writable pointers but only writes to the update.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		update->groups[i].has_statistic_changes = game_results_counters_find_changes(
			(s_game_results_counter *)current->groups[i], k_results_statistic_count,
			(s_game_results_counter *)previous->groups[i],
			update->groups[i].statistics);
		update->groups[i].has_medal_changes = game_results_counters_find_changes(
			(s_game_results_counter *)&current->groups[i][s_game_results_snapshot::k_medal_counter_offset], k_game_medal_count,
			(s_game_results_counter *)&previous->groups[i][s_game_results_snapshot::k_medal_counter_offset],
			update->groups[i].medals);
		for (j = 0; j < (long)k_results_damage_categories; j++)
		{
			update->groups[i].entries[j].flag = game_results_counters_find_changes(
				(s_game_results_counter *)&current->groups[i][RESULT_DAMAGE_COUNTER(j)], k_results_category_statistics,
				(s_game_results_counter *)&previous->groups[i][RESULT_DAMAGE_COUNTER(j)],
				update->groups[i].entries[j].counters);
		}
	}

	// Keep the two directions of each matchup separate.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		for (j = 0; j < (long)k_results_slot_count; j++)
		{
			update->pairs[i][j].flag = game_results_counters_find_changes(
				(s_game_results_counter *)current->pairs[i][j], k_results_pair_statistics,
				(s_game_results_counter *)previous->pairs[i][j],
				update->pairs[i][j].counters);
		}
	}

	// Compare team totals with the last snapshot.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		update->counters[i].flag = game_results_counters_find_changes(
			(s_game_results_counter *)current->counters[i], k_results_statistic_count,
			(s_game_results_counter *)previous->counters[i],
			update->counters[i].counters);
	}

	// A machine change replaces its whole record.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_game_results_machine const *machine = &current->addresses[0][i];
		s_address_update *machine_update = &update->addresses[0][i];

		if (memcmp(machine, &previous->addresses[0][i], sizeof(*machine)) != 0)
		{
			machine_update->address = *machine;
			machine_update->flag = true;
		}
		else
		{
			machine_update->flag = false;
		}
	}
}

// Copies only changed counter values, preserving destination flags.
static inline void game_results_counters_apply_changes(
	s_game_results_counter *counters, long count, s_game_results_counter const *update)
{
	long i;

	for (i = 0; i < count; i++)
	{
		if (update[i].has_new_value)
			counters[i].value = update[i].value;
	}
}

/* Applies an update to a snapshot. The snapshot keeps its own has_end_time because the update omits it.
   The function copies changed player-pair counters twice and declares each loop's index separately
   to match the original's code. */
// @retail 0x001988e0
void game_results_apply_update(s_game_results_snapshot *record, s_game_results_update *update)
{
	record->has_start_time = update->has_start_time;
	if (record->has_start_time)
		record->start_time = update->start_time;
	record->is_final = update->is_final;
	if (record->is_final)
		record->end_time = update->end_time;

	// A partial update preserves the rest of the player record.
	for (long i = 0; i < (long)k_results_slot_count; i++)
	{
		s_game_results_player_update *player_update = &update->players[0][i];
		if (player_update->changed)
		{
			s_game_results_player_view *player = &record->players[0][i];
			player->active = player_update->view.active;
			player->standing = player_update->view.standing;
			if (player_update->full)
				*player = player_update->view;
		}
	}

	// Apply team standings and scores before any complete replacement.
	for (long i = 0; i < (long)k_results_slot_count; i++)
	{
		s_entry_update *team_update = &update->entries[0][i];
		if (team_update->changed)
		{
			s_game_results_team_entry *team = &record->entries[0][i];
			team->active = team_update->entry.active;
			team->standing = team_update->entry.standing;
			team->score = team_update->entry.score;
			if (team_update->full)
				*team = team_update->entry;
		}
	}

	// Keep unchanged statistics, medals and damage counts.
	for (long i = 0; i < (long)k_results_slot_count; i++)
	{
		s_counter_group_update *group = &update->groups[i];

		if (group->has_statistic_changes)
			game_results_counters_apply_changes(record->groups[i], k_results_statistic_count, group->statistics);
		if (group->has_medal_changes)
			game_results_counters_apply_changes(&record->groups[i][s_game_results_snapshot::k_medal_counter_offset],
				k_game_medal_count, group->medals);
		for (long j = 0; j < (long)k_results_damage_categories; j++)
		{
			if (group->entries[j].flag)
				game_results_counters_apply_changes(&record->groups[i][RESULT_DAMAGE_COUNTER(j)],
					k_results_category_statistics, group->entries[j].counters);
		}
	}

	for (long i = 0; i < (long)k_results_slot_count; i++)
	{
		for (long j = 0; j < (long)k_results_slot_count; j++)
		{
			s_pair_update *pair = &update->pairs[i][j];

			if (pair->flag)
			{
				for (long pass = 0; pass < (long)k_pair_copy_passes; pass++)
					game_results_counters_apply_changes(record->pairs[i][j], k_results_pair_statistics, pair->counters);
			}
		}
	}

	// Refresh the team totals that changed.
	for (long i = 0; i < (long)k_results_slot_count; i++)
	{
		s_counters_update *group = &update->counters[i];

		if (group->flag)
			game_results_counters_apply_changes(record->counters[i], k_results_statistic_count, group->counters);
	}

	// Replace changed machines, including slots that became empty.
	for (long i = 0; i < (long)k_results_slot_count; i++)
	{
		s_address_update *machine_update = &update->addresses[0][i];
		s_game_results_machine *machine = &record->addresses[0][i];
		if (machine_update->flag)
			*machine = machine_update->address;
	}
}

// Returns true if first_player ranks lower by standing, then score.
// Missing standing (-1) sorts before first place.
// @retail 0x00199010
bool __stdcall game_results_player_is_ranked_below(long first_player, long second_player, const void *context)
{
	long result = game_results_get_player_view(first_player)->standing - game_results_get_player_view(second_player)->standing;
	if (result == 0)
		result = game_results_get_player_view(second_player)->score - game_results_get_player_view(first_player)->score;
	return result > 0;
}

// Returns true if first_team ranks lower by signed standing, then score.
// Missing standing (0xff) sorts as -1, before first place.
// @retail 0x00199060
bool __stdcall game_results_team_is_ranked_below(long first_team, long second_team, const void *context)
{
	long result = (char)g_game_results.teams[first_team].standing - (char)g_game_results.teams[second_team].standing;
	if (result == 0)
		result = (short)g_game_results.teams[second_team].score - (short)g_game_results.teams[first_team].score;
	return result > 0;
}

/* Lists active players and teams by standing, with missing standings first. Both lists are empty until the
   results are valid and final. */
// @retail 0x1990b0
void game_results_list_players_and_teams(long *player_indices, long *player_count, long *team_count, long *team_indices)
{
	if (g_game_results.valid && g_game_results.final)
	{
		long i;

		*player_count = 0;
		for (i = 0; i < (long)k_results_slot_count; i++)
		{
			if (game_results_get_player_view(i)->active)
				player_indices[(*player_count)++] = i;
		}
		{
			c_array_sorter sorter;

			sorter.sort_4byte(player_indices, *player_count, game_results_player_is_ranked_below, 0);
		}

		*team_count = 0;
		for (i = 0; i < (long)k_results_slot_count; i++)
		{
			if (g_game_results.teams[i].active)
				team_indices[(*team_count)++] = i;
		}
		{
			c_array_sorter sorter;

			sorter.sort_4byte(team_indices, *team_count, game_results_team_is_ranked_below, 0);
		}
	}
	else
	{
		*player_count = 0;
		*team_count = 0;
	}
}

// Machine lookups and online ratings both take the block starting at g_game_results.valid.
// The address table skips the roster and scores to reach the machine records.
struct s_address_table
{
	byte before_addresses[offsetof(s_game_results, addresses) - offsetof(s_game_results, valid)];
	s_game_results_machine entries[k_results_slot_count];
};

// Puts a machine address into the first free place of the results; returns its index, or -1 when full.
// @retail 0x001991f0
long game_results_add_machine(s_address_table *table, byte const *address)
{
	long index = NONE;
	dword i;
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		if (!table->entries[i].used)
		{
			index = i;
			break;
		}
	}
	if (index != NONE)
	{
		memset(&table->entries[index], 0, sizeof(table->entries[index]));
		table->entries[index].used = true;
		memcpy(table->entries[index].hardware_address, address, (long)sizeof(s_machine_address));
	}
	return index;
}

// Finds the place of a machine in the results by its address, or -1.
// @retail 0x00199250
long game_results_find_machine(s_address_table *table, byte const *address)
{
	long result = NONE;
	dword i;
	for (i = 0; i < (long)k_results_slot_count && result == NONE; i++)
	{
		if (table->entries[i].used && memcmp(table->entries[i].hardware_address, address, (long)sizeof(s_machine_address)) == 0)
			result = i;
	}
	return result;
}

// Returns a player or team counter once the results are valid and final, or NONE.
// Pass a player slot from 0 through 15 without the high bits of the player index.
// Pass NONE for the team to read the player counter. The team takes precedence if both are given.
// @retail 0x1969a0
long game_results_get_statistic(long player_slot, long team_index, long statistic_index)
{
	long result = NONE;
	if (g_game_results.valid && g_game_results.final)
	{
		result = game_results_peek_statistic(player_slot, statistic_index, team_index);
	}
	return result;
}

// Finds the machine in the results that is marked as the host of the game, or -1.
// @retail 0x199290
long game_results_find_host_machine(byte *results_from_valid)
{
	s_address_table *view = (s_address_table *)results_from_valid;
	long result = NONE;
	dword index;

	for (index = 0; index < (long)k_results_slot_count; index++)
	{
		if (result != NONE)
		{
			break;
		}
		if (view->entries[index].used && view->entries[index].is_host)
		{
			result = index;
		}
	}
	return result;
}

// Match setup uses the full s_player_settings_block, beyond the configuration
// in s_game_results_player_view. Party teams take the first active player's clan ID if present.
// Roster changes use s_result_player_identity for the signed address index.
struct s_game_results_player
{
	bool active;
	byte address_index;
	byte identity[sizeof(t_player_key)];
	byte unknown_between_identity_and_configuration[2];
	struct
	{
		byte name_appearance_and_group_title[offsetof(s_player_settings_block, team_index) -
			sizeof(g_network_empty_identifier)];
		byte clan_id[sizeof(g_network_empty_identifier)];
		char team_index;
		byte handicap_through_rated_playlist[offsetof(s_player_settings_block, adjusted_skill_level) -
			offsetof(s_player_settings_block, handicap)];
		short adjusted_skill_level;
		short hopper_skill_level;
		long rating_points;
	} configuration;
	char standing;
	byte spare_result_byte;
	short score;
};
CHECK_SIZE(s_game_results_player, sizeof(s_game_results_player_view));
CHECK_OFFSET(s_game_results_player, configuration, 0x10);
CHECK_OFFSET(s_game_results_player, standing, 0xa0);
CHECK_LAYOUT(offsetof(s_game_results_player, configuration.clan_id) ==
	offsetof(s_game_results_player, configuration) + offsetof(s_player_properties, clan_id));
CHECK_LAYOUT(offsetof(s_game_results_player, configuration.hopper_skill_level) ==
	offsetof(s_game_results_player, configuration) + offsetof(s_player_settings_block, hopper_skill_level));
CHECK_LAYOUT(offsetof(s_game_results_player, configuration.rating_points) ==
	offsetof(s_game_results_player, configuration) + offsetof(s_player_settings_block, rating_points));

// g_game_results.players[index] begins at the active flag, four bytes into the entry.
// Its standing, spare byte and score occupy the first four bytes of the next entry.
// For the last player they occupy the four bytes after the last entry.
// s_game_results_player names the team and rating fields.
// RESULT_PLAYER_AT(slot)->standing is g_game_results.players[slot].standing.
// This lookup must start at the whole results object even when the console names the player records separately.
#define RESULT_PLAYER_AT(index) ((s_game_results_player *)&g_game_results.players[(index)])

// The player and machine views both start at valid, after the recorder's private fields.
struct s_results_players_view
{
	byte before_players[offsetof(s_game_results, players) - offsetof(s_game_results, valid)];
	s_game_results_player players[k_results_slot_count];
};

// The local player assignments are the start of s_players_globals. The machine pass
// copies its entire address array before changing the results.
struct s_machine_addresses
{
	byte addresses[k_results_slot_count][sizeof(s_machine_address)];
};

CHECK_SIZE(s_machine_addresses, sizeof(((s_players_globals *)0)->machine_addresses));

// Returns the player in this slot of the player pool, or null for NONE, a slot past the used ones or an empty one.
// The machine pass keeps a local copy of the pool pointer for the original compiler.
static inline s_player_datum *machine_player_try_get(long index)
{
	s_record_pool *pool = g_player_records;

	if (index != NONE && index >= 0 && index < pool->high_water_index)
	{
		s_player_datum *player = (s_player_datum *)(pool->data + pool->size * index);

		if (player->identifier != 0)
			return player;
	}
	return 0;
}

// Updates machine slots for players with a machine index. Frees unreferenced slots
// before adding missing machines. Even a vacant player's active record can retain a slot.
// If the table fills, missing machines keep the index k_no_result_machine.
// @retail 0x199310
void game_results_update_player_machines(byte *results_from_valid)
{
	s_machine_addresses machines =
		*(s_machine_addresses *)((s_players_globals *)g_local_player_assignments)->machine_addresses;
	s_results_players_view *view = (s_results_players_view *)results_from_valid;
	s_address_table *table = (s_address_table *)results_from_valid;
	dword used_machine_mask = 0;
	long i;
	dword j;

	// Active records retain machine slots even after players leave.
	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		s_player_datum *player = machine_player_try_get(i);

		if (player && player->machine_index != NONE)
			view->players[i].address_index = (byte)game_results_find_machine(table, machines.addresses[player->machine_index]);
		if (view->players[i].active && view->players[i].address_index != k_no_result_machine)
			used_machine_mask |= 1 << view->players[i].address_index;
	}

	// Make abandoned slots available before adding new machines.
	for (j = 0; j < (long)k_results_slot_count; j++)
	{
		if (!(used_machine_mask & (1 << j)))
			memset(&table->entries[j], 0, sizeof(table->entries[j]));
	}

	// Players sharing a machine reuse the first slot assigned to it.
	for (j = 0; j < (long)k_results_slot_count; j++)
	{
		s_player_datum *player = machine_player_try_get(j);

		if (player && player->machine_index != NONE && view->players[j].address_index == k_no_result_machine)
		{
			view->players[j].address_index = (byte)game_results_find_machine(table, machines.addresses[player->machine_index]);
			if (view->players[j].address_index == k_no_result_machine)
				view->players[j].address_index = (byte)game_results_add_machine(table, machines.addresses[player->machine_index]);
		}
	}
}

void game_results_set_start_time(void);
long network_observer_find_channel_by_machine(
	s_network_observer *observer, long owner, s_machine_address const *address);

/* Returns true for a participating team (0 through 7) in a team game.
   The statborg holds player and team scores.
   These score and participation helpers are inline to match the original's code. */
static __forceinline bool game_results_team_has_participated(long team)
{
	bool result = false;

	if (game_engine_is_team_variant() && team >= 0 && team < k_variant_team_limit)
	{
		result = (game_engine_multiplayer_state()->participating_teams & (1 << team)) != 0;
	}
	return result;
}

// Returns the team's current round score, or NONE if unavailable.
static __forceinline long game_results_read_running_team_score(long team)
{
	long result = NONE;

	if (game_engine_statborg_inline() && game_engine_is_team_variant() && game_results_team_has_participated(team))
	{
		result = game_engine_statborg_inline()->teams[team].round_score;
	}
	return result;
}

/* Updates teams, player settings and machines each tick. The local machine is marked as host if listed.
   Score changes refresh whole-game standings. Team round scores are clamped to 0 through SHRT_MAX.
   game_engine_record_final_scores stores the totals.
   The while loop, short team number and two ways to read a team's score match the original's code. */
// @retail 0x195ed0
void game_results_update(void)
{
	if (g_game_results.enabled && !g_game_results.final)
	{
		if (!g_game_results_began_at.flag)
		{
			game_results_set_start_time();
		}

		// Remember every team that takes part, even if it later loses all its players.
		long team = 0;
		while (team < (long)k_results_slot_count)
		{
			if (game_engine_team_has_participated(team))
			{
				if (!g_game_results.teams[team].active)
				{
					g_game_results.teams[team].active = true;
				}
				if (!g_game_results.team_mode)
				{
					g_game_results.team_mode = true;
				}
			}
			team++;
		}

		// Copy current settings before rebuilding the player-to-machine mapping.
		for (long index = 0; index < (long)k_results_slot_count; index++)
		{
			s_player_datum *player = machine_player_try_get(index);

			if (player)
			{
				s_game_results_player *record = RESULT_PLAYER_AT(index);

				memcpy(&record->configuration, &player->settings, sizeof(record->configuration));
				record->address_index = k_no_result_machine;
				if (g_game_results.team_mode)
				{
					long team = record->configuration.team_index;

					if (team != NONE)
					{
						s_game_results_team_entry *entry = &g_game_results.teams[team];

						if (!entry->active)
						{
							entry->active = true;
							entry->score = 0;
							entry->standing = k_no_result_standing;
						}
					}
				}
				g_game_results.counters.player_counters[index][k_games_played_stat].value = 1;
			}
		}

		// Each display rank is twice the number ahead plus a tie bit.
		// Dividing by two gives tied players or teams the same standing.
		// The low word of each player index selects the results slot.
		if ((bool)((game_engine_multiplayer_state()->flags >> (long)_scores_changed_bit) & 1))
		{
			s_score_display ranking;
			long display_index;

			game_engine_build_standings(&ranking, _rank_whole_game, false);
			for (display_index = 0; display_index < ranking.team_count; display_index++)
			{
				short team = ranking.teams[display_index];
				s_game_results_team_entry *entry = &g_game_results.teams[team];

				entry->standing = ranking.team_ranks[display_index] / 2;
				entry->score = (short)(game_results_read_running_team_score(team) < 0 ? 0 :
					(game_results_read_running_team_score(team) > k_maximum_result_score
					? k_maximum_result_score : statborg_get_team_score(team)));
			}
			for (display_index = 0; display_index < ranking.player_count; display_index++)
			{
				g_game_results.players[ranking.players[display_index] & k_player_slot_mask].standing =
					ranking.player_ranks[display_index] / 2;
			}
		}

		// Mark the local machine as host and check remote connections through the simulation watcher.
		game_results_update_player_machines(&g_game_results.valid);
		for (long index = 0; index < (long)k_results_slot_count; index++)
		{
			s_game_results_machine *machine = &g_game_results.addresses[index];

			if (machine->used)
			{
				if (!memcmp(g_transport_and_bandwidth_globals.hardware_address,
					machine->hardware_address, (long)sizeof(s_machine_address)))
				{
					machine->is_host = true;
					machine->connected = true;
				}
				else
				{
					s_network_observer *observer;
					bool connected;

					// Keep this channel check inline, as in the original update loop.
					// The watcher and observer take the six address bytes as one s_machine_address.
					machine->is_host = false;
					observer = g_simulation_session_tracker->channel_monitor;
					connected = false;
					if (observer && simulation_watcher_find_machine(g_simulation_session_tracker,
						(s_machine_address const *)machine->hardware_address) != NONE)
					{
						long channel = network_observer_find_channel_by_machine(observer, _simulation_channel_owner,
							(s_machine_address const *)machine->hardware_address);

						if (channel != NONE &&
							RESULTS_CHANNEL_STATE(observer, channel) == _network_observer_channel_state_established)
						{
							connected = true;
						}
					}
					machine->connected = connected;
				}
			}
		}
	}
}

/* Closes the results. In multiplayer, tries to report them for a matching registered online round
   or marks any other round in progress to end early. The host tries to queue complete results for upload.
   Builds the statistics screen rows if a game engine is active. */
// @retail 0x196390
void game_results_finish(void)
{
	g_game_results.final = true;
	if (_game_state_multiplayer == g_current_game->game_type)
	{
		long host_index;
		host_index = game_results_find_host_machine(&g_game_results.valid);
		bool is_local_host = false;

		// Both machine lookups and the rating calculation start at the first shared byte, valid.
		if (host_index != NONE)
		{
			is_local_host = game_results_find_machine((s_address_table *)&g_game_results.valid,
				g_transport_and_bandwidth_globals.hardware_address) == host_index;
		}
		if (online_round_get_status(g_game_results.round_id_low, g_game_results.round_id_high) == _online_round_status_registered)
		{
			online_round_report_results((s_match_player_rating_collection *)&g_game_results.valid);
		}
		else if (ONLINE_ROUND->state)
		{
			ONLINE_ROUND->should_end_early = true;
			ONLINE_ROUND->should_skip_statistics = false;
		}
		if (is_local_host)
		{
			if (!g_game_results.is_incomplete)
			{
				online_result_upload_game_results(&g_game_results.valid);
			}
		}
	}
	postgame_statistics_build_rows();
}

// On leaving a multiplayer map, stops recording and closes unfinished results as incomplete.
// @retail 0x195e90
void game_results_finish_incomplete(void)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		if (g_game_results.enabled)
		{
			g_game_results.enabled = false;
		}
		if (!g_game_results.final)
		{
			g_game_results.is_incomplete = true;
			game_results_finish();
		}
	}
}

/* Updates open results from the host's snapshot. A final snapshot closes them. */
// @retail 0x1973f0
void game_results_load_snapshot(s_game_results_snapshot *record)
{
	if (!g_game_results.final)
	{
		g_game_results_began_at.flag = record->has_start_time;
		g_game_results_began_at.value = record->start_time;
		g_game_results_ended_at.flag = record->has_end_time;
		g_game_results_ended_at.value = record->end_time;
		memcpy(game_results_get_player_view(0), record->players, sizeof(record->players));
		memcpy(&g_game_results.counters, record->groups, sizeof(g_game_results.counters));
		memcpy(g_game_results.teams, record->entries, sizeof(record->entries));
		memcpy(g_game_results.addresses, record->addresses, sizeof(record->addresses));
		if (record->is_final)
		{
			game_results_finish();
		}
	}
}

// Records the start time and marks the listed host, if any, as the initial host.
// @retail 0x199460
void game_results_set_start_time(void)
{
	long index = game_results_find_host_machine(&g_game_results.valid);

	g_game_results_began_at.flag = true;
	g_game_results_began_at.value = time(NULL);
	if (index != NONE)
	{
		g_game_results.addresses[index].was_initial_host = true;
	}
}

// Marks only the given machine as host. An unused index or -1 clears the host flag on all used slots.
// @retail 0x1994a0
void game_results_set_host_machine(long index)
{
	long i;

	for (i = 0; i < (long)k_results_slot_count; i++)
	{
		if (g_game_results.addresses[i].used)
		{
			g_game_results.addresses[i].is_host = i == index;
		}
	}
}

// Stores the end time. If there is no host, the local machine becomes host if it is in the results.
// @retail 0x196430
void game_results_set_end_time(void)
{
	long index = game_results_find_host_machine(&g_game_results.valid);

	g_game_results_ended_at.flag = true;
	g_game_results_ended_at.value = time(NULL);
	if (index == NONE)
	{
		index = game_results_find_machine((s_address_table *)&g_game_results.valid,
			g_transport_and_bandwidth_globals.hardware_address);
		game_results_set_host_machine(index);
	}
}

// The roster copies the configuration of s_game_results_player as bytes and uses a signed
// address_index to mark a new player without a machine as NONE.
struct s_result_player_identity
{
	bool active;
	char address_index;
	byte identity[sizeof(t_player_key)];
	byte unknown_between_identity_and_configuration[2];
	byte configuration[sizeof(s_player_settings_block)];
	char standing;
	byte spare_result_byte;
	short score;
};

CHECK_SIZE(s_result_player_identity, sizeof(s_game_results_player_view));

// Kills and deaths against one opponent move together in a single dword.
CHECK_LAYOUT(sizeof(s_game_results_counter) * k_results_pair_statistics == sizeof(dword));

// Returns the player in a slot or null, like machine_player_try_get. The global pool is used directly here to
// match the lookup in the original's roster loop.
static inline s_player_datum *record_player_try_get(long player_slot)
{
	s_player_datum *result = 0;

	if (player_slot != NONE && player_slot >= 0 && player_slot < g_player_records->high_water_index)
	{
		s_player_datum *player = (s_player_datum *)(g_player_records->data + g_player_records->size * player_slot);

		if (player->identifier != 0)
			result = player;
	}
	return result;
}

// Returns true if the player keys match. This identifies a player who moves to another roster slot.
static inline bool record_identifier_equal(void const *first, void const *second)
{
	return memcmp(first, second, sizeof(t_player_key)) == 0;
}

/* Moves records and counters by player ID. Events use the new indices or -1 for unmatched players.
   New players and vacant slots lose all player and opponent counters.
   Vacant slots keep their records. New players inherit the slot's score. */
// @retail 0x196470
void game_results_rearrange_players(void)
{
	if (g_game_results.enabled && !g_game_results.final)
	{
		long old_slot_for_player[k_results_slot_count];
		long player_for_old_slot[k_results_slot_count];
		dword pairs[k_results_slot_count][k_results_slot_count];
		s_result_player_identity previous_players[k_results_slot_count];
		s_game_results_counter previous_player_counters[k_results_slot_count][k_results_player_stride];
		s_result_player_identity *current_players = (s_result_player_identity *)game_results_get_player_view(0);
		dword (*current_pairs)[k_results_slot_count] =
			(dword (*)[k_results_slot_count])g_game_results.counters.pairs;
		s_result_event *sample = (s_result_event *)g_game_results.samples;
		s_result_player_identity *player_record;
		long current_slot;
		long previous_slot;
		long i;
		long j;

		// The two tables map between previous and current roster slots in both directions.
		for (i = 0; i < (long)k_results_slot_count; i++)
		{
			old_slot_for_player[i] = NONE;
			player_for_old_slot[i] = NONE;
		}
		for (current_slot = 0; current_slot < (long)k_results_slot_count; current_slot++)
		{
			s_player_datum *player = record_player_try_get(current_slot);

			if (player)
			{
				for (previous_slot = 0; previous_slot < (long)k_results_slot_count; previous_slot++)
				{
					if (game_results_get_player_view(previous_slot)->active &&
						record_identifier_equal(player->key, game_results_get_player_view(previous_slot)->identity))
					{
						if (player_for_old_slot[previous_slot] == NONE)
						{
							player_for_old_slot[previous_slot] = current_slot;
							old_slot_for_player[current_slot] = previous_slot;
						}
						break;
					}
				}
			}
		}

		// Move returning players by identity and initialize newcomers without changing the score.
		memcpy(previous_players, current_players, sizeof(previous_players));
		current_slot = 0;
		do
		{
			s_player_datum *player = record_player_try_get(current_slot);

			if (player)
			{
				player_record = &current_players[current_slot];

				if (old_slot_for_player[current_slot] == NONE)
				{
					player_record->active = true;
					memcpy(player_record->identity, player->key, sizeof(player_record->identity));
					memcpy(player_record->configuration, &player->settings, sizeof(player_record->configuration));
					player_record->standing = NONE;
					player_record->address_index = NONE;
				}
				else
				{
					*player_record = previous_players[old_slot_for_player[current_slot]];
				}
			}
			current_slot++;
		}
		while (current_slot < (long)k_results_slot_count);

		// Move player statistics with their owners.
		memcpy(previous_player_counters, g_game_results.counters.player_counters, sizeof(previous_player_counters));
		for (current_slot = 0; current_slot < (long)k_results_slot_count; current_slot++)
		{
			s_game_results_counter *player_row = g_game_results.counters.player_counters[current_slot];

			if (old_slot_for_player[current_slot] == NONE)
				memset(player_row, 0, sizeof(g_game_results.counters.player_counters[current_slot]));
			else
				memcpy(player_row, previous_player_counters[old_slot_for_player[current_slot]],
					sizeof(g_game_results.counters.player_counters[current_slot]));
		}

		// Each matchup follows both players to their new slots.
		memcpy(pairs, current_pairs, sizeof(pairs));
		for (i = 0; i < (long)k_results_slot_count; i++)
		{
			long first_slot = old_slot_for_player[i];

			for (j = 0; j < (long)k_results_slot_count; j++)
			{
				if (old_slot_for_player[j] != NONE && first_slot != NONE)
					current_pairs[i][j] = pairs[first_slot][old_slot_for_player[j]];
				else
					current_pairs[i][j] = 0;
			}
		}

		// Remap player indices in recorded events and clear unmatched indices.
		// The recorder copies each event as whole words. Here s_result_event exposes the two player slots.
		for (i = 0; i < (long)k_results_event_capacity; i++, sample++)
		{
			char *player = sample->players;

			for (j = 0; j < (long)k_event_player_count; j++, player++)
			{
				long old_slot = *player;

				if (old_slot != NONE && old_slot >= 0 && old_slot < (long)k_results_slot_count)
					*player = (char)player_for_old_slot[old_slot];
				else
					*player = NONE;
			}
		}
		game_results_update_player_machines(&g_game_results.valid);
	}
}

// Returns the index of the player's current unit or, if that is gone, of the previous one, which can still supply
// a position. NONE if there is neither.
inline long results_player_unit(s_player_datum const *player)
{
	long result = NONE;
	if (player->unit_index != NONE)
		result = player->unit_index;
	else if (player->previous_unit_index != NONE)
		result = player->previous_unit_index;
	return result;
}

// Returns true if it writes the world position of the player's current or previous unit.
// Uses the previous unit only if the current one is gone. Returns false if neither exists.
// The pointer to the parameter matches the original's code.
// @retail 0x1994d0
bool player_get_body_position(long player_index, point3f *position)
{
	bool result = false;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long unit_index = results_player_unit(player);
	point3f *const *position_reference = &position;

	if (unit_index != NONE)
	{
		object_get_world_position(unit_index, *position_reference);
		result = true;
	}

	return result;
}

// Marks participating teams. A team stays in the results even if every player leaves.
// @retail 0x196780
void game_results_mark_active_teams(void)
{
	if (g_game_results.enabled && !g_game_results.final)
	{
		long team;

		for (team = 0; team < (long)k_results_slot_count; team++)
		{
			if (game_engine_team_has_participated(team) && !g_game_results.teams[team].active)
			{
				g_game_results.teams[team].active = true;
			}
		}
	}
}

// Returns the hardware address from a session member's identity.
// The simulation watcher compares only this part of the identity.
// The two checks below pass six address bytes to the watcher as one s_machine_address.
static inline s_machine_address results_member_machine_address(s_session_member const *member)
{
	return member->identity.machine;
}

// Returns true if the simulation watcher knows this address and it matches the current session host.
static inline bool results_machine_is_host(byte const *address)
{
	bool result = false;
	c_network_game_session *session = g_simulation_session_tracker->session;

	if (session && simulation_watcher_find_machine(g_simulation_session_tracker, (s_machine_address const *)address) != NONE)
	{
		s_machine_address host = results_member_machine_address(&session->members[session->host_member_index]);

		if (memcmp(address, &host, sizeof(host)) == 0)
			result = true;
	}
	return result;
}

// Returns true if the simulation watcher knows the remote machine and its simulation channel is established.
static inline bool results_machine_is_connected(byte const *address)
{
	bool result = false;
	s_network_observer *observer = g_simulation_session_tracker->channel_monitor;

	if (observer && simulation_watcher_find_machine(g_simulation_session_tracker, (s_machine_address const *)address) != NONE)
	{
		long channel = network_observer_find_channel_by_machine(observer, _simulation_channel_owner,
			(s_machine_address const *)address);

		if (channel != NONE && RESULTS_CHANNEL_STATE(observer, channel) == _network_observer_channel_state_established)
			result = true;
	}
	return result;
}

/* Initializes results at map start. Clears the block from valid onward and resets event tracking even without a
   multiplayer engine. With an engine, copies the rules, roster, teams and machines from the options and looks up the
   matchmaking playlist (hopper). Starts recording except on distributed clients, which keep their flags and receive
   results from the host. */
// @retail 0x195a40
void game_results_start(void)
{
	memset(&g_game_results.valid, 0, sizeof(g_game_results) - offsetof(s_game_results, valid));
	g_game_results.sample_index = 0;
	g_game_results.event_time = (dword)time(NULL);
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		s_current_game const *options = g_current_game;

		g_game_results.round_id_low = options->game_id_low;
		g_game_results.round_id_high = options->game_id_high;

		// The hopper supplies the matchmaking restrictions and localized names.
		g_game_results.hopper_index = options->hopper_index;
		if (g_game_results.hopper_index != NONE)
		{
			s_matchmaking_hopper *hopper = matchmaking_hopper_get(options->hopper_index);

			if (hopper)
			{
				g_game_results.uses_team_parties = hopper->type == _matchmaking_hopper_type_teams_party_of_team;
				long party_limited = matchmaking_hopper_is_party_limited(hopper);
				g_game_results.is_party_limited = (byte)party_limited;
				long has_teams = matchmaking_hopper_has_teams(hopper);
				g_game_results.hopper_has_teams = (byte)has_teams;
				char const (*names)[k_matchmaking_hopper_name_length] = hopper->names;
				for (long i = 0; i < k_language_count; i++)
					utf8_string_to_utf16_string(names[i], g_game_results.names[i], k_matchmaking_hopper_name_length);
			}
		}

		// The original stores both halves again after the hopper calls.
		g_game_results.round_id_low = options->game_id_low;
		g_game_results.round_id_high = options->game_id_high;

		// The variant starts at variant_header and spans the full rules record.
		memcpy(g_game_results.options, options->variant_header, sizeof(g_game_results.options));
		g_game_results.map_id = options->map_id;
		memcpy(g_game_results.map_path, options->map_path, sizeof(g_game_results.map_path));

		// Players on the same machine share a slot in the address table.
		// The full configuration extends past the configuration array in the ordinary view.
		for (dword i = 0; i < (long)k_results_slot_count; i++)
		{
			s_game_options_player const *player = &options->players[i];
			s_game_results_player *record = (s_game_results_player *)&g_game_results.players[i];

			record->active = player->active;
			if (record->active)
			{
				memcpy(record->identity, player->id, sizeof(player->id));
				memcpy(&record->configuration, player->configuration, sizeof(record->configuration));
				record->address_index = (byte)game_results_find_machine(
					(s_address_table *)&g_game_results.valid, player->machine);
				if (record->address_index == k_no_result_machine)
					record->address_index = (byte)game_results_add_machine(
						(s_address_table *)&g_game_results.valid, player->machine);
			}
		}

		// Only the first active player on each team can supply its clan ID, rating and level.
		g_game_results.team_mode = g_game_results.variant_flags & k_variant_teams_flag;
		if (g_game_results.team_mode)
		{
			for (dword i = 0; i < (long)k_results_slot_count; i++)
			{
				s_game_results_player_view *record = &g_game_results.players[i];

				if (record->active)
				{
					long team = record->team_index;

					if (team != NONE && !g_game_results.teams[team].active)
					{
						s_game_results_team_entry *entry = &g_game_results.teams[team];

						entry->active = true;
						entry->standing = k_no_result_standing;
						entry->score = 0;
						memset(entry->identity, 0, sizeof(entry->identity));
						// Both writes set entry->matchmaking_level through the first of three rows of four shorts to
						// match the original's code.
						long row = team * (long)k_rows_per_team;
						entry->matchmaking_rating = NONE;
						((short (*)[k_team_row_columns])g_game_results.teams)[row][k_team_level_column] = NONE;
						// The extended view names the clan ID and rating fields within the settings.
						if (g_game_results.uses_team_parties &&
							memcmp(((s_game_results_player *)record)->configuration.clan_id, g_network_empty_identifier,
								sizeof(g_network_empty_identifier)) != 0)
						{
							memcpy(entry->identity, ((s_game_results_player *)record)->configuration.clan_id, sizeof(entry->identity));
							entry->matchmaking_rating = ((s_game_results_player *)record)->configuration.rating_points;
							((short (*)[k_team_row_columns])g_game_results.teams)[row][k_team_level_column] =
								((s_game_results_player *)record)->configuration.hopper_skill_level;
						}
					}
				}
			}
		}

		// Record the initial host before a later migration can change it.
		bool local_host = results_machine_is_host(g_transport_and_bandwidth_globals.hardware_address);
		for (dword i = 0; i < (long)k_results_slot_count; i++)
		{
			s_game_results_machine *machine = &g_game_results.addresses[i];

			if (machine->used)
			{
				bool host = results_machine_is_host(machine->hardware_address);

				machine->is_host = host;
				machine->was_initial_host = host;
				if (local_host)
				{
					if (host)
						machine->connected = true;
					else
						machine->connected = results_machine_is_connected(machine->hardware_address);
				}
				else if (host)
					machine->connected = results_machine_is_connected(machine->hardware_address);
				else
					machine->connected = false;
			}
		}
		g_game_results.valid = true;

		if (g_current_game->simulation_mode != _simulation_distributed_client)
		{
			g_game_results.enabled = true;
			g_game_results.locked = false;
			game_results_rearrange_players();
			game_results_mark_active_teams();
		}
	}
}


// @flags /O2 /Ob1 /Gr
/* GAME_RESULTS_RECORD_AND_UPDATES.CPP: game speed (the input recording: counter clamps, the
   snapshot of the input state into a record, and the packet codecs that
   write a record's changes into a bit stream and merge them back) */

#include "base_definitions.h"
#include "globals.h"
#include "bitstream.h"
#include "input_record.h"
#include <string.h>
#include <time.h>

s_counter_bits g_game_results_statistic_table[86] =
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
	{ "oddball-time-with-ball", 0, 0, 32767, 15 },
	{ "oddball-unused", 0, 0, 1023, 10 },
	{ "oddball-kills-as-carrier", 0, 0, 32767, 15 },
	{ "oddball-ball-carrier-kills", 0, 0, 1023, 10 },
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
	{ "damage-kills", 0, 0, 1023, 10 },
	{ "damage-deaths", 0, 0, 1023, 10 },
	{ "damage-betrayals", 0, 0, 1023, 10 },
	{ "damage-suicides", 0, 0, 1023, 10 },
	{ "damage-shots-fire", 0, 0, 32767, 15 },
	{ "damage-shots-hit", 0, 0, 32767, 15 },
	{ "damage-headshots", 0, 0, 32767, 15 },
	{ "player-vs-player-kills", 0, 0, 1023, 10 },
	{ "player-vs-player-deaths", 0, 0, 1023, 10 },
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
	{ "medeal-killed-vehicle", 0, 0, 1023, 10 },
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
	{ "ctf-bomb-defused", 0, 0, 1023, 10 },
	{ "unused1", 0, 0, 1023, 10 },
	{ "unused2", 0, 0, 1023, 10 },
	{ "unused3", 0, 0, 1023, 10 },
	{ "unused4", 0, 0, 1023, 10 },
	{ "unused5", 0, 0, 1023, 10 },
	{ "unused6", 0, 0, 1023, 10 },
	{ "unused7", 0, 0, 1023, 10 },
	{ "unused8", 0, 0, 1023, 10 }
};

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Adds to a statistic of a player, a team or both, held within the limits of that statistic.
// @retail 0x001967d0
void game_results_add_statistic(long a, long c, long b, long delta)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long minimum = g_game_results_statistic_table[b].minimum;
		long maximum = g_game_results_statistic_table[b].maximum;
		if (a != NONE)
		{
			s_input_counter *counter = &g_game_results.counters.all[a * 0x1b5 + b];
			counter->value = PIN(counter->value + delta, minimum, maximum);
		}
		if (c != NONE)
		{
			s_input_counter *counter = &g_game_results.counters.counters[0][c * 0x2d + b];
			counter->value = PIN(counter->value + delta, minimum, maximum);
		}
	}
}

// Sets a statistic of a player, a team or both, held within the limits of that statistic.
// @retail 0x001968b0
void game_results_set_statistic(long a, long c, long b, long value)
{
	if (g_game_results.enabled && !g_game_results.locked)
	{
		long minimum = g_game_results_statistic_table[b].minimum;
		long maximum = g_game_results_statistic_table[b].maximum;
		if (a != NONE)
		{
			s_input_counter *counter = &g_game_results.counters.all[a * 0x1b5 + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
		if (c != NONE)
		{
			s_input_counter *counter = &g_game_results.counters.counters[0][c * 0x2d + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
	}
}

// Reads a statistic of a player or a team, whether or not the results are final.
// @retail 0x00196960
long game_results_peek_statistic(long a, long b, long c)
{
	long result = NONE;
	if (a != NONE)
		result = g_game_results.counters.all[a * 0x1b5 + b].value;
	if (c != NONE)
		result = g_game_results.counters.counters[0][c * 0x2d + b].value;
	return result;
}

// Copies the times, players, teams, statistics and machines of the results into a record to compare and send.
// @retail 0x00197360
void game_results_take_snapshot(s_input_record *record)
{
	memset(record, 0, sizeof(*record));
	record->has_start_time = g_game_results_began_at.flag;
	if (record->has_start_time)
		record->start_time = g_game_results_began_at.value;
	byte flag8 = ((s_flagged_value *)(g_game_results_player_records.match_header + 0x28))->flag;
	record->has_end_time = flag8;
	if (flag8)
		record->end_time = ((s_flagged_value *)(g_game_results_player_records.match_header + 0x28))->value;
	record->is_final = g_game_results.final;
	memcpy(record->devices, input_device(0), sizeof(record->devices));
	memcpy(record->groups, &g_game_results.counters, sizeof(g_game_results.counters));
	memcpy(record->entries, g_game_results.teams, sizeof(record->entries));
	memcpy(record->addresses, g_game_results.addresses, sizeof(record->addresses));
}

// Writes a list of counters: a bit for each, and the value of those that changed in its own number of bits.
// @retail 0x00197480
void game_results_counters_encode(s_bitstream *stream, s_input_counter *counters, long count, s_counter_bits *ranges)
{
	long i;
	for (i = 0; i < count; i++)
	{
		stream_write_bit(stream, counters[i].flag);
		if (counters[i].flag)
		{
			long value = counters[i].value - ranges[i].minimum;
			stream_write_checked(stream, value, ranges[i].bits);
		}
	}
}

// Reads a list of changed counters; false if a value is above the maximum of its statistic.
// @retail 0x00197590
bool game_results_counters_decode(s_bitstream *stream, s_input_counter *counters, long count, s_counter_bits *ranges)
{
	bool result = true;
	long i;
	for (i = 0; i < count; i++)
	{
		counters[i].flag = stream_read_bit(stream);
		if (counters[i].flag)
		{
			long value = bitstream_read_number(stream, ranges[i].bits) + ranges[i].minimum;
			result = result && value <= ranges[i].maximum;
			counters[i].value = value;
		}
	}
	return result;
}

/* writes an update (198540) into the bit stream */
// @retail 0x197680
void game_results_update_encode(s_bitstream *stream, void *results)
{
	s_input_update *update = (s_input_update *)results;
	long i;
	long j;

	stream_write_bit(stream, update->has_start_time);
	if (update->has_start_time)
		bitstream_write_buffer(stream, &update->start_time, 32);
	stream_write_bit(stream, update->is_final);
	if (update->is_final)
		bitstream_write_buffer(stream, &update->end_time, 32);

	for (i = 0; i < 16; i++)
	{
		s_device_update *device = &update->devices[0][i];

		stream_write_bit(stream, device->changed);
		if (device->changed)
		{
			stream_write_bit(stream, device->full);
			if (device->full)
			{
				bitstream_write_buffer(stream, &device->view, sizeof(device->view) * 8);
			}
			else
			{
				stream_write_bit(stream, device->view.active);
				stream_write_checked(stream, device->view.button + 1, 5);
			}
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_entry_update *entry = &update->entries[0][i];

		stream_write_bit(stream, entry->changed);
		if (entry->changed)
		{
			stream_write_bit(stream, entry->full);
			if (entry->full)
			{
				bitstream_write_buffer(stream, &entry->entry, sizeof(entry->entry) * 8);
			}
			else
			{
				stream_write_bit(stream, entry->entry.active);
				stream_write_checked(stream, (char)entry->entry.standing + 1, 5);
				bitstream_write_number(stream, entry->entry.value & 0xffff, 16);
			}
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_counter_group_update *group = &update->groups[i];

		stream_write_bit(stream, group->has_statistic_changes);
		if (group->has_statistic_changes)
			game_results_counters_encode(stream, group->first, 45, g_game_results_statistic_table);
		stream_write_bit(stream, group->has_medal_changes);
		if (group->has_medal_changes)
			game_results_counters_encode(stream, group->second, 32, &g_game_results_statistic_table[54]);
		for (j = 0; j < 45; j++)
		{
			stream_write_bit(stream, group->entries[j].flag);
			if (group->entries[j].flag)
				game_results_counters_encode(stream, group->entries[j].counters, 7, &g_game_results_statistic_table[45]);
		}
	}

	for (i = 0; i < 16; i++)
	{
		for (j = 0; j < 16; j++)
		{
			s_pair_update *pair = &update->pairs[i][j];

			stream_write_bit(stream, pair->flag);
			if (pair->flag)
				game_results_counters_encode(stream, pair->counters, 2, &g_game_results_statistic_table[52]);
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_counters_update *counters = &update->counters[i];

		stream_write_bit(stream, counters->flag);
		if (counters->flag)
			game_results_counters_encode(stream, counters->counters, 45, g_game_results_statistic_table);
	}

	for (i = 0; i < 16; i++)
	{
		s_address_update *address = &update->addresses[0][i];

		stream_write_bit(stream, address->flag);
		if (address->flag)
		{
			bitstream_write_buffer(stream, address->address.data, 48);
			stream_write_bit(stream, address->address.data[6]);
			stream_write_bit(stream, address->address.data[7]);
			stream_write_bit(stream, address->address.data[9]);
			stream_write_bit(stream, address->address.data[8]);
			stream_write_bit(stream, address->address.data[10]);
		}
	}
}

/* reads a 16 bit signed value */
static inline short stream_read_short(s_bitstream *stream)
{
	long value = bitstream_read_number(stream, 16);

	if (value & 0x8000)
		value |= 0xffff0000;
	return (short)value;
}

/* reads an update (197680) from the bit stream; false when a counter is out
   of its range or the stream ran out */
// @retail 0x197d80
byte game_results_update_decode(s_bitstream *stream, void *results)
{
	s_input_update *update = (s_input_update *)results;
	bool success = true;
	long i;
	long j;

	memset(update, 0, sizeof(*update));
	update->has_start_time = bitstream_read_flag(stream);
	if (update->has_start_time)
		bitstream_read_buffer(stream, &update->start_time, 32);
	update->is_final = bitstream_read_flag(stream);
	if (update->is_final)
		bitstream_read_buffer(stream, &update->end_time, 32);

	for (i = 0; i < 16; i++)
	{
		s_device_update *device = &update->devices[0][i];

		device->changed = stream_read_bit(stream);
		if (device->changed)
		{
			device->full = stream_read_bit(stream);
			if (device->full)
			{
				bitstream_read_buffer(stream, &device->view, sizeof(device->view) * 8);
			}
			else
			{
				device->view.active = stream_read_bit(stream);
				device->view.button = (char)bitstream_read_number(stream, 5) - 1;
			}
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_entry_update *entry = &update->entries[0][i];

		entry->changed = stream_read_bit(stream);
		if (entry->changed)
		{
			entry->full = stream_read_bit(stream);
			if (entry->full)
			{
				bitstream_read_buffer(stream, &entry->entry, sizeof(entry->entry) * 8);
			}
			else
			{
				entry->entry.active = stream_read_bit(stream);
				entry->entry.standing = (char)bitstream_read_number(stream, 5) - 1;
				entry->entry.value = stream_read_short(stream);
			}
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_counter_group_update *group = &update->groups[i];

		group->has_statistic_changes = stream_read_bit(stream);
		if (group->has_statistic_changes)
			success = success && game_results_counters_decode(stream, group->first, 45, g_game_results_statistic_table);
		group->has_medal_changes = stream_read_bit(stream);
		if (group->has_medal_changes)
			success = success && game_results_counters_decode(stream, group->second, 32, &g_game_results_statistic_table[54]);
		for (j = 0; j < 45; j++)
		{
			group->entries[j].flag = stream_read_bit(stream);
			if (group->entries[j].flag)
				success = success && game_results_counters_decode(stream, group->entries[j].counters, 7, &g_game_results_statistic_table[45]);
		}
	}

	for (i = 0; i < 16; i++)
	{
		for (j = 0; j < 16; j++)
		{
			s_pair_update *pair = &update->pairs[i][j];

			pair->flag = stream_read_bit(stream);
			if (pair->flag)
				success = success && game_results_counters_decode(stream, pair->counters, 2, &g_game_results_statistic_table[52]);
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_counters_update *counters = &update->counters[i];

		counters->flag = stream_read_bit(stream);
		if (counters->flag)
			success = success && game_results_counters_decode(stream, counters->counters, 45, g_game_results_statistic_table);
	}

	for (i = 0; i < 16; i++)
	{
		s_address_update *address = &update->addresses[0][i];

		address->flag = stream_read_bit(stream);
		if (address->flag)
		{
			bitstream_read_buffer(stream, address->address.data, 48);
			address->address.data[6] = stream_read_bit(stream);
			address->address.data[7] = stream_read_bit(stream);
			address->address.data[9] = stream_read_bit(stream);
			address->address.data[8] = stream_read_bit(stream);
			address->address.data[10] = stream_read_bit(stream);
		}
	}

	return success && !stream_overflowed(stream);
}

// Marks and copies the counters that differ from the previous ones; true if any does.
// @retail 0x001984e0
bool game_results_counters_find_changes(s_input_counter *current, long count, s_input_counter *previous, s_input_counter *out)
{
	bool changed = false;
	long i;
	for (i = 0; i < count; i++)
	{
		if (current[i].value != previous[i].value)
		{
			out[i].flag = 1;
			out[i].value = current[i].value;
			changed = true;
		}
		else
		{
			out[i].flag = 0;
		}
	}
	return changed;
}

/* builds the update that turns the previous record into the current one: the
   changed values, and the whole device or entry when more than its active
   flag and button (or value) changed */
// @retail 0x198540
void __stdcall game_results_build_update(s_input_record const *previous, s_input_record const *current, s_input_update *update)
{
	long i;
	long j;

	memset(update, 0, sizeof(*update));
	update->has_start_time = current->has_start_time;
	if (update->has_start_time)
		update->start_time = current->start_time;
	update->is_final = current->is_final;
	if (update->is_final)
		update->end_time = current->end_time;

	for (i = 0; i < 16; i++)
	{
		s_device_update *device_delta = &update->devices[0][i];
		s_input_device_view const *device = &current->devices[0][i];
		s_input_device_view const *previous_device = &previous->devices[0][i];

		if (memcmp(device, previous_device, sizeof(*device)) != 0)
		{
			s_input_device_view view;

			device_delta->changed = true;
			device_delta->view.active = device->active;
			device_delta->view.button = device->button;
			view = *previous_device;
			view.active = device->active;
			view.button = device->button;
			if (memcmp(&view, device, sizeof(view)) != 0)
			{
				device_delta->view = *device;
				device_delta->full = true;
			}
		}
		else
		{
			device_delta->changed = false;
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_input_entry const *entry = &current->entries[0][i];
		s_input_entry const *baseline_entry = &previous->entries[0][i];
		s_entry_update *entry_update = &update->entries[0][i];

		if (memcmp(entry, baseline_entry, sizeof(*entry)) != 0)
		{
			s_input_entry value;

			entry_update->changed = true;
			entry_update->entry.active = entry->active;
			entry_update->entry.standing = entry->standing;
			entry_update->entry.value = entry->value;
			value = *baseline_entry;
			value.active = entry->active;
			value.standing = entry->standing;
			value.value = entry->value;
			if (memcmp(&value, entry, sizeof(value)) != 0)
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

	for (i = 0; i < 16; i++)
	{
		update->groups[i].has_statistic_changes = game_results_counters_find_changes((s_input_counter *)current->groups[i], 45, (s_input_counter *)previous->groups[i], update->groups[i].first);
		update->groups[i].has_medal_changes = game_results_counters_find_changes((s_input_counter *)&current->groups[i][45], 32, (s_input_counter *)&previous->groups[i][45], update->groups[i].second);
		for (j = 0; j < 45; j++)
		{
			update->groups[i].entries[j].flag = game_results_counters_find_changes((s_input_counter *)&current->groups[i][78 + j * 8], 7, (s_input_counter *)&previous->groups[i][78 + j * 8], update->groups[i].entries[j].counters);
		}
	}

	for (i = 0; i < 16; i++)
	{
		for (j = 0; j < 16; j++)
		{
			update->pairs[i][j].flag = game_results_counters_find_changes((s_input_counter *)current->pairs[i][j], 2, (s_input_counter *)previous->pairs[i][j], update->pairs[i][j].counters);
		}
	}

	for (i = 0; i < 16; i++)
	{
		update->counters[i].flag = game_results_counters_find_changes((s_input_counter *)current->counters[i], 45, (s_input_counter *)previous->counters[i], update->counters[i].counters);
	}

	for (i = 0; i < 16; i++)
	{
		s_input_address const *address = &current->addresses[0][i];
		s_address_update *address_update = &update->addresses[0][i];

		if (memcmp(address, &previous->addresses[0][i], sizeof(*address)) != 0)
		{
			address_update->address = *address;
			address_update->flag = true;
		}
		else
		{
			address_update->flag = false;
		}
	}
}

/* copies the counters an update flags into the record's counters */
static inline void game_results_counters_apply_changes(s_input_counter *counters, long count, s_input_counter const *update)
{
	long i;

	for (i = 0; i < count; i++)
	{
		if (update[i].flag)
			counters[i].value = update[i].value;
	}
}

/* applies an update to a record. The three 16-element loops are flat like game_results_build_update's, and
   every loop declares its own index in its header: the loop optimiser orders the terms of its strength-reduced
   address sums by the numbers of its temporaries, which follow the count of symbols made ahead of them, and
   retail's three sums (the first group loop's `[eax + edi]` and the entries block's `add edx, eax; lea eax,
   [edx + ecx + 0xc6c]`) come out only with this count */
// @retail 0x001988e0
void game_results_apply_update(s_input_record *record, s_input_update *update)
{
	record->has_start_time = update->has_start_time;
	if (record->has_start_time)
		record->start_time = update->start_time;
	record->is_final = update->is_final;
	if (record->is_final)
		record->end_time = update->end_time;

	for (long i = 0; i < 16; i++)
	{
		s_device_update *device = &update->devices[0][i];
		if (device->changed)
		{
			s_input_device_view *d = &record->devices[0][i];
			d->active = device->view.active;
			d->button = device->view.button;
			if (device->full)
				*d = device->view;
		}
	}

	for (long i = 0; i < 16; i++)
	{
		s_entry_update *entry = &update->entries[0][i];
		if (entry->changed)
		{
			s_input_entry *e = &record->entries[0][i];
			e->active = entry->entry.active;
			e->standing = entry->entry.standing;
			e->value = entry->entry.value;
			if (entry->full)
				*e = entry->entry;
		}
	}

	for (long i = 0; i < 16; i++)
	{
		s_counter_group_update *group = &update->groups[i];

		if (group->has_statistic_changes)
			game_results_counters_apply_changes(record->groups[i], 45, group->first);
		if (group->has_medal_changes)
			game_results_counters_apply_changes(&record->groups[i][45], 32, group->second);
		for (long j = 0; j < 45; j++)
		{
			if (group->entries[j].flag)
				game_results_counters_apply_changes(&record->groups[i][78 + j * 8], 7, group->entries[j].counters);
		}
	}

	for (long i = 0; i < 16; i++)
	{
		for (long j = 0; j < 16; j++)
		{
			s_pair_update *pair = &update->pairs[i][j];

			if (pair->flag)
			{
				for (long k = 0; k < 2; k++)
					game_results_counters_apply_changes(record->pairs[i][j], 2, pair->counters);
			}
		}
	}

	for (long i = 0; i < 16; i++)
	{
		s_counters_update *group = &update->counters[i];

		if (group->flag)
			game_results_counters_apply_changes(record->counters[i], 45, group->counters);
	}

	for (long i = 0; i < 16; i++)
	{
		s_address_update *address = &update->addresses[0][i];
		s_input_address *d = &record->addresses[0][i];
		if (address->flag)
			*d = address->address;
	}
}

// Tells whether a player sorts after another: by a worse standing, or by a lower score when equal.
// @retail 0x00199010
bool __stdcall game_results_player_is_ranked_below(long a, long b, const void *context)
{
	long result = input_device(a)->button - input_device(b)->button;
	if (result == 0)
		result = input_device(b)->axis - input_device(a)->axis;
	return result > 0;
}

// Tells whether a team sorts after another: by a worse standing, or by a lower score when equal.
// @retail 0x00199060
bool __stdcall game_results_team_is_ranked_below(long a, long b, const void *context)
{
	long result = (char)g_game_results.teams[a].standing - (char)g_game_results.teams[b].standing;
	if (result == 0)
		result = (short)g_game_results.teams[b].value - (short)g_game_results.teams[a].value;
	return result > 0;
}

/* the sort routines (src/unknown_13dcd0.cpp); the third parameter is never read */
#include "array_sort.h"

/* lists the active devices and the active entries, each sorted */
// @retail 0x1990b0
void game_results_list_players_and_teams(long *devices, long *device_count, long *entry_count, long *entries)
{
	if (g_game_results.valid && g_game_results.final)
	{
		long i;

		*device_count = 0;
		for (i = 0; i < 16; i++)
		{
			if (input_device(i)->active)
				devices[(*device_count)++] = i;
		}
		{
			c_array_sorter sorter;

			sorter.sort_4byte(devices, *device_count, game_results_player_is_ranked_below, 0);
		}

		*entry_count = 0;
		for (i = 0; i < 16; i++)
		{
			if (g_game_results.teams[i].active)
				entries[(*entry_count)++] = i;
		}
		{
			c_array_sorter sorter;

			sorter.sort_4byte(entries, *entry_count, game_results_team_is_ranked_below, 0);
		}
	}
	else
	{
		*device_count = 0;
		*entry_count = 0;
	}
}
struct s_address_table
{
	byte unknown00[0xdc24];
	struct
	{
		byte address[6];
		byte used;
		byte unknown07[4];
	} entries[16];
};

// Puts a machine address into the first free place of the results; returns its index, or -1 when full.
// @retail 0x001991f0
long game_results_add_machine(s_address_table *table, byte const *address)
{
	long index = NONE;
	dword i;
	for (i = 0; i < 16; i++)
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
		table->entries[index].used = 1;
		memcpy(table->entries[index].address, address, 6);
	}
	return index;
}

// Finds the place of a machine in the results by its address, or -1.
// @retail 0x00199250
long game_results_find_machine(s_address_table *table, byte const *address)
{
	long result = NONE;
	dword i;
	for (i = 0; i < 16 && result == NONE; i++)
	{
		if (table->entries[i].used && memcmp(table->entries[i].address, address, 6) == 0)
			result = i;
	}
	return result;
}


// Gets a statistic of a player or a team once the results are final, or -1.
// @retail 0x1969a0
long game_results_get_statistic(long a, long c, long b)
{
	long result = NONE;
	if (g_game_results.valid && g_game_results.final)
	{
		result = game_results_peek_statistic(a, b, c);
	}
	return result;
}

/* the results globals at 0x510cb0 hold the sixteen addresses of g_game_results.addresses */
struct s_results_globals_view
{
	byte unknown0000[0xdc24];
	s_input_address addresses[16];
};

// Finds the machine in the results that hosts the game at present, or -1.
// @retail 0x199290
long game_results_find_host_machine(byte *results)
{
	s_results_globals_view *view = (s_results_globals_view *)results;
	long result = NONE;
	dword index;

	for (index = 0; index < 16; index++)
	{
		if (result != NONE)
		{
			break;
		}
		if (view->addresses[index].data[6] && view->addresses[index].data[8])
		{
			result = index;
		}
	}
	return result;
}

/* the results' view of the players: their machine's address slot */
struct s_results_player_slot
{
	bool active;
	byte address_index;
	byte unknown02[0xa4 - 2];
};

struct s_results_players_view
{
	byte unknown0000[0x384];
	s_results_player_slot players[16];
};

/* the machines' addresses (g_local_player_assignments + 0x30) and the players' machines */
struct s_machine_addresses
{
	byte addresses[16][6];
};

struct s_machine_table_view
{
	byte unknown00[0x30];
	s_machine_addresses machines;
};

struct s_machine_player
{
	short salt;
	byte unknown02[0x1a - 2];
	short machine_index;
};

static inline s_machine_player *machine_player_try_get(long index)
{
	s_record_pool *data = g_player_records;

	if (index != NONE && index >= 0 && index < data->high_water_index)
	{
		s_machine_player *player = (s_machine_player *)(data->data + data->size * index);

		if (player->salt != 0)
			return player;
	}
	return 0;
}

// Notes which machine each player is on, drops the machines without players and adds the new ones.
// @retail 0x199310
void game_results_update_player_machines(byte *results)
{
	s_machine_addresses machines = ((s_machine_table_view *)g_local_player_assignments)->machines;
	s_results_players_view *view = (s_results_players_view *)results;
	s_address_table *table = (s_address_table *)results;
	dword used = 0;
	long i;
	dword j;

	for (i = 0; i < 16; i++)
	{
		s_machine_player *player = machine_player_try_get(i);

		if (player && player->machine_index != NONE)
			view->players[i].address_index = (byte)game_results_find_machine(table, machines.addresses[player->machine_index]);
		if (view->players[i].active && view->players[i].address_index != 0xff)
			used |= 1 << view->players[i].address_index;
	}

	for (j = 0; j < 16; j++)
	{
		if (!(used & (1 << j)))
			memset(&table->entries[j], 0, sizeof(table->entries[j]));
	}

	for (j = 0; j < 16; j++)
	{
		s_machine_player *player = machine_player_try_get(j);

		if (player && player->machine_index != NONE && view->players[j].address_index == 0xff)
		{
			view->players[j].address_index = (byte)game_results_find_machine(table, machines.addresses[player->machine_index]);
			if (view->players[j].address_index == 0xff)
				view->players[j].address_index = (byte)game_results_add_machine(table, machines.addresses[player->machine_index]);
		}
	}
}

#include "online_round_state.h"

long __stdcall online_round_get_status(long a, long b);
void online_round_report_results(byte *results);
void __stdcall online_result_upload_game_results(byte *results);
void postgame_statistics_build_rows(void);

#include "game_engine_shared_rules.h"

struct s_score_display;
void game_engine_build_standings(s_score_display *display, long mode, bool fallback);
long statborg_get_team_score(long team);
void game_results_set_start_time(void);
struct s_network_observer;
struct s_simulation_world_owner;
struct s_session_machine_address;
struct s_machine_address;
long simulation_watcher_find_machine(s_simulation_world_owner const *watcher, s_machine_address const *address);
long network_observer_find_channel_by_machine(s_network_observer *observer, long owner, s_session_machine_address const *address);

/* the players and teams in the order of their ranks (0x6c bytes, filled by game_engine_build_standings) */
struct s_results_ranking
{
	long players[16];
	short teams[8];
	char player_ranks[16];
	char team_ranks[8];
	short player_count;
	short team_count;
};

/* a player's record in the game results (0xa4 bytes, sixteen from 0x511034) */
struct s_game_results_player
{
	bool active;
	byte address_index;
	byte identity[0xe];
	struct
	{
		byte unknown00[0x70];
		byte team_identity[12];
		char team_index;
		byte unknown7d[0xd];
		short matchmaking_level;
		long matchmaking_rating;
	} configuration;
	char rank;
	byte unknowna1[3];
};

/* inline copies of game_engine_team_is_active (0x161e60) and of the team
   score (statborg_get_team_score), which retail inlines here */
static __forceinline bool game_results_team_is_in_game(long team)
{
	bool result = false;

	if (game_engine_is_team_variant() && team >= 0 && team < 8)
	{
		result = (game_engine_multiplayer_state()->team_mask & (1 << team)) != 0;
	}
	return result;
}

static __forceinline long game_results_read_running_team_score(long team)
{
	long result = NONE;

	if (game_engine_statborg_inline() && game_engine_is_team_variant() && game_results_team_is_in_game(team))
	{
		result = game_engine_statborg_inline()->teams[team].score;
	}
	return result;
}

/* updates the game results: the active teams, the players' configurations,
   the ranks and scores, and which machines are still connected */
// The teams flag is re-read after every store into a player record or team entry, which MSVC does only when the
// flag and the stored data are one object: the records are written through the results object's input entries
// (the same bytes input_device() returns). Loop 1 is a while loop, both file-local team helpers are forced inline
// (this function is their only caller), the rank loop's team is a short, and the third team-score read is the call
// to 0x1587f0 that retail keeps out of line.
// @retail 0x195ed0
void game_results_update(void)
{
	if (g_game_results.enabled && !g_game_results.final)
	{
		if (!g_game_results_began_at.flag)
		{
			game_results_set_start_time();
		}
		long team = 0;
		while (team < 16)
		{
			if (game_engine_team_is_active(team))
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
		for (long index = 0; index < 16; index++)
		{
			s_machine_player *player = machine_player_try_get(index);

			if (player)
			{
				s_game_results_player *record = (s_game_results_player *)((s_input_device_view *)((byte *)g_game_results.input.entries + 4) + index);

				memcpy(&record->configuration, (byte *)player + 0x44, sizeof(record->configuration));
				record->address_index = 0xff;
				if (g_game_results.team_mode)
				{
					long team = record->configuration.team_index;

					if (team != NONE)
					{
						s_input_entry *entry = &g_game_results.teams[team];

						if (!entry->active)
						{
							entry->active = true;
							entry->value = 0;
							entry->standing = 0xff;
						}
					}
				}
				g_game_results.counters.groups[index][0].value = 1;
			}
		}
		if ((bool)((game_engine_multiplayer_state()->flags >> 5) & 1))
		{
			s_results_ranking ranking;
			long rank;

			game_engine_build_standings((s_score_display *)&ranking, 1, false);
			for (rank = 0; rank < ranking.team_count; rank++)
			{
				short team = ranking.teams[rank];
				s_input_entry *entry = &g_game_results.teams[team];

				entry->standing = ranking.team_ranks[rank] / 2;
				entry->value = (short)(game_results_read_running_team_score(team) < 0 ? 0 : (game_results_read_running_team_score(team) > 0x7fff ? 0x7fff : statborg_get_team_score(team)));
			}
			for (rank = 0; rank < ranking.player_count; rank++)
			{
				((s_game_results_player *)((s_input_device_view *)((byte *)g_game_results.input.entries + 4) + (ranking.players[rank] & 0xffff)))->rank = ranking.player_ranks[rank] / 2;
			}
		}
		game_results_update_player_machines(&g_game_results.valid);
		for (long index = 0; index < 16; index++)
		{
			s_input_address *address = &g_game_results.addresses[index];

			if (address->data[6])
			{
				if (!memcmp(g_transport_and_bandwidth_globals.hardware_address, address->data, 6))
				{
					address->data[8] = true;
					address->data[7] = true;
				}
				else
				{
					s_network_observer *observer;
					bool connected;

					address->data[8] = false;
					observer = *(s_network_observer **)((byte *)g_simulation_session_tracker + 8);
					connected = false;
					if (observer && simulation_watcher_find_machine((s_simulation_world_owner *)g_simulation_session_tracker,
						(s_machine_address const *)address->data) != NONE)
					{
						long channel = network_observer_find_channel_by_machine(observer, 3,
							(s_session_machine_address const *)address->data);

						if (channel != NONE && *(long *)((byte *)observer + channel * 0x528 + 0xa8) == 7)
						{
							connected = true;
						}
					}
					address->data[7] = connected;
				}
			}
		}
	}
}


/* starts the game results: the host records its own address and the
   results go to the session's link */
// @retail 0x196390
void game_results_finish(void)
{
	g_game_results.final = true;
	if (2 == g_current_game_options->state)
	{
		long index;
		index = game_results_find_host_machine(&g_game_results.valid);
		bool local = false;

		if (index != NONE)
		{
			local = game_results_find_machine((s_address_table *)&g_game_results.valid, g_transport_and_bandwidth_globals.hardware_address) == index;
		}
		if (online_round_get_status(g_game_results.round_id_low, g_game_results.round_id_high) == 2)
		{
			online_round_report_results(&g_game_results.valid);
		}
		else if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state)
		{
			((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_end_early = true;
			((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_skip_statistics = false;
		}
		if (local)
		{
			if (!g_game_results.is_incomplete)
			{
				online_result_upload_game_results(&g_game_results.valid);
			}
		}
	}
	postgame_statistics_build_rows();
}

// Stops recording when the map is left, and closes results that are not final as cut short.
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

/* plays the record of one tick back into the input globals */
// @retail 0x1973f0
void game_results_load_snapshot(s_input_record *record)
{
	if (!g_game_results.final)
	{
		g_game_results_began_at.flag = record->has_start_time;
		g_game_results_began_at.value = record->start_time;
		((s_flagged_value *)(g_game_results_player_records.match_header + 0x28))->flag = record->has_end_time;
		((s_flagged_value *)(g_game_results_player_records.match_header + 0x28))->value = record->end_time;
		memcpy(input_device(0), record->devices, sizeof(record->devices));
		memcpy(&g_game_results.counters, record->groups, sizeof(g_game_results.counters));
		memcpy(g_game_results.teams, record->entries, sizeof(record->entries));
		memcpy(g_game_results.addresses, record->addresses, sizeof(record->addresses));
		if (record->is_final)
		{
			game_results_finish();
		}
	}
}

// Stores the time the game started and marks the machine that hosted it then.
// @retail 0x199460
void game_results_set_start_time(void)
{
	long index = game_results_find_host_machine(&g_game_results.valid);

	g_game_results_began_at.flag = true;
	g_game_results_began_at.value = time(NULL);
	if (index != NONE)
	{
		g_game_results.addresses[index].data[9] = true;
	}
}

// Marks one machine of the results as the host and clears the mark of all others.
// @retail 0x1994a0
void game_results_set_host_machine(long index)
{
	long i;

	for (i = 0; i < 16; i++)
	{
		if (g_game_results.addresses[i].data[6])
		{
			g_game_results.addresses[i].data[8] = i == index;
		}
	}
}

/* retail calls game_results_set_host_machine here; LTCG inlines it in this build */
// @retail 0x196430
void game_results_set_end_time(void)
{
	long index = game_results_find_host_machine(&g_game_results.valid);

	((s_flagged_value *)(g_game_results_player_records.match_header + 0x28))->flag = true;
	((s_flagged_value *)(g_game_results_player_records.match_header + 0x28))->value = time(NULL);
	if (index == NONE)
	{
		index = game_results_find_machine((s_address_table *)&g_game_results.valid, g_transport_and_bandwidth_globals.hardware_address);
		game_results_set_host_machine(index);
	}
}

/* a player as the input record sees it: its identifier and the settings
   the record keeps of it */
struct s_record_player
{
	short salt;
	byte unknown02[2];
	byte identifier[12];
	byte unknown10[0x44 - 0x10];
	byte settings[0x90];
};

/* a device entry as the players' identifiers and settings fill it */
struct s_record_device
{
	bool active;
	char address_index;
	byte identifier[12];
	byte unknown0e[2];
	byte settings[0x90];
	char rank;
	byte unknowna1[3];
};

/* the two counters of a pair of players */
struct s_counter_pair
{
	s_input_counter counters[2];
};

/* the samples' two player indices (game_results_recording.cpp) */
struct s_game_results_event_words
{
	dword data[9];
};

struct s_record_sample
{
	byte unknown00;
	char players[2];
	byte unknown03[0x24 - 3];
};


static inline s_record_player *record_player_try_get(long index)
{
	s_record_player *result = 0;

	if (index != NONE && index >= 0 && index < g_player_records->high_water_index)
	{
		s_record_player *player = (s_record_player *)(g_player_records->data + g_player_records->size * index);

		if (player->salt != 0)
			result = player;
	}
	return result;
}

static inline bool record_identifier_equal(void const *a, void const *b)
{
	return memcmp(a, b, 12) == 0;
}

// game_results_rearrange_players and the one results object (2026-12-05): with g_game_results.valid..g_game_results_machines
// as one 0xdcd8-byte global, this function goes 0 -> 158 (the other users keep
// their code). Retail tests the second player loop's `index != NONE` on a
// separate counter (`cmp dword ptr [esp+0x14], 0xffffff5c`); our compiler keeps
// that counter only while the records' base minus 0xa4 lies below the start of
// the records' symbol, and inside one object folds the test into a pointer
// compare against it. Taking the records from a symbol at 0x511034 matches
// again, so retail reaches them through a symbol starting between 0x510fa1 and
// 0x511034. The game build binds the pieces to one object instead
// (include/game_results_object.h).
/* the players changed: moves each player's devices, counters and samples
   from the slot of its identifier to its own index */
// @retail 0x196470
void game_results_rearrange_players(void)
{
	if (g_game_results.enabled && !g_game_results.final)
	{
		long player_slots[16];
		long slot_players[16];
		s_counter_pair pairs[16][16];
		s_record_device devices[16];
		s_input_counter groups[16][0x1b5];
		s_record_device *current_devices = (s_record_device *)input_device(0);
		s_counter_pair (*current_pairs)[16] = (s_counter_pair (*)[16])g_game_results.counters.pairs;
		s_record_sample *sample = (s_record_sample *)(*(s_game_results_event_words (*)[1000])g_game_results.samples);
		s_record_device *device;
		long player_index;
		long slot;
		long i;
		long j;

		for (i = 0; i < 16; i++)
		{
			player_slots[i] = NONE;
			slot_players[i] = NONE;
		}
		for (player_index = 0; player_index < 16; player_index++)
		{
			s_record_player *player = record_player_try_get(player_index);

			if (player)
			{
				for (slot = 0; slot < 16; slot++)
				{
					if (input_device(slot)->active && record_identifier_equal(player->identifier, input_device(slot)->participant_identity))
					{
						if (slot_players[slot] == NONE)
						{
							slot_players[slot] = player_index;
							player_slots[player_index] = slot;
						}
						break;
					}
				}
			}
		}

		memcpy(devices, current_devices, sizeof(devices));
		player_index = 0;
		do
		{
			s_record_player *player = record_player_try_get(player_index);

			if (player)
			{
				device = &current_devices[player_index];

				if (player_slots[player_index] == NONE)
				{
					device->active = true;
					memcpy(device->identifier, player->identifier, sizeof(device->identifier));
					memcpy(device->settings, player->settings, sizeof(device->settings));
					device->rank = NONE;
					device->address_index = NONE;
				}
				else
				{
					*device = devices[player_slots[player_index]];
				}
			}
			player_index++;
		}
		while (player_index < 16);

		memcpy(groups, g_game_results.counters.groups, sizeof(groups));
		for (player_index = 0; player_index < 16; player_index++)
		{
			s_input_counter *group = g_game_results.counters.groups[player_index];

			if (player_slots[player_index] == NONE)
				memset(group, 0, sizeof(g_game_results.counters.groups[player_index]));
			else
				memcpy(group, groups[player_slots[player_index]], sizeof(g_game_results.counters.groups[player_index]));
		}

		memcpy(pairs, current_pairs, sizeof(pairs));
		for (i = 0; i < 16; i++)
		{
			long first_slot = player_slots[i];

			for (j = 0; j < 16; j++)
			{
				if (player_slots[j] != NONE && first_slot != NONE)
					current_pairs[i][j] = pairs[first_slot][player_slots[j]];
				else
					*(dword *)&current_pairs[i][j] = 0;
			}
		}

		for (i = 0; i < 1000; i++, sample++)
		{
			char *player = sample->players;

			for (j = 0; j < 2; j++, player++)
			{
				long index = *player;

				if (index != NONE && index >= 0 && index < 16)
					*player = (char)slot_players[index];
				else
					*player = NONE;
			}
		}
		game_results_update_player_machines(&g_game_results.valid);
	}
}

/* the players (0x21c bytes each): the unit and the dead unit */
struct s_results_player
{
	byte unknown00[0x2c];
	long unit_index;
	long dead_unit_index;
	byte unknown34[0x21c - 0x34];
};

point3f *object_get_world_position(long object_index, point3f *result);

inline long results_player_unit(s_results_player const *player)
{
	long result = NONE;
	if (player->unit_index != NONE)
		result = player->unit_index;
	else if (player->dead_unit_index != NONE)
		result = player->dead_unit_index;
	return result;
}



/* where a player's unit, or its dead unit, is. Retail passes position on the
   stack: reading it through its address keeps it there */
// @retail 0x1994d0
bool player_get_body_position(long player_index, point3f *position)
{
	bool result = false;
	s_results_player *player = (s_results_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_results_player));
	long unit_index = results_player_unit(player);
	point3f *const *position_reference = &position;

	if (unit_index != NONE)
	{
		object_get_world_position(unit_index, *position_reference);
		result = true;
	}

	return result;
}
bool game_engine_team_is_active(long team);

/* marks every active team as in the game */
// @retail 0x196780
void game_results_mark_active_teams(void)
{
	if (g_game_results.enabled && !g_game_results.final)
	{
		long team;

		for (team = 0; team < 16; team++)
		{
			if (game_engine_team_is_active(team) && !g_game_results.teams[team].active)
			{
				g_game_results.teams[team].active = true;
			}
		}
	}
}

// The no-argument retail entry needs a single shared results object.
// The current split globals do not hold its sixteen player records.
// This core body remains disabled until that storage has one valid binding.

#include "matchmaking_hopper.h"
#include "simulation_view_records.h"

s_surface_description *matchmaking_hopper_get(long index);
bool matchmaking_hopper_is_party_limited(s_surface_description *p);
bool matchmaking_hopper_has_teams(s_surface_description *p);
void utf8_string_to_utf16_string(char const *source, word *destination, long destination_count);

static inline s_machine_address results_host_machine(byte const *address)
{
	return *(s_machine_address const *)(address + 0xa);
}

/* whether the machine at this address is the host of the session's game */
static inline bool results_machine_is_host(byte const *address)
{
	bool result = false;
	byte *session = *(byte **)((byte *)g_simulation_session_tracker + 0xc);

	if (session && simulation_watcher_find_machine((s_simulation_world_owner *)g_simulation_session_tracker, (s_machine_address const *)address) != NONE)
	{
		s_machine_address host = results_host_machine(session + 0x58 + *(long *)(session + 0x40) * 0x10c);

		if (memcmp(address, &host, sizeof(host)) == 0)
			result = true;
	}
	return result;
}

/* whether the machine at this address has a connected channel */
static inline bool results_machine_is_connected(byte const *address)
{
	bool result = false;
	s_network_observer *observer = *(s_network_observer **)((byte *)g_simulation_session_tracker + 8);

	if (observer && simulation_watcher_find_machine((s_simulation_world_owner *)g_simulation_session_tracker, (s_machine_address const *)address) != NONE)
	{
		long channel = network_observer_find_channel_by_machine(observer, 3, (s_session_machine_address const *)address);

		if (channel != NONE && *(long *)((byte *)observer + channel * 0x528 + 0xa8) == 7)
			result = true;
	}
	return result;
}

/* starts the game results: clears them and fills in the options, the players, the teams and the machines */
// @retail 0x195a40
void game_results_start(void)
{
	memset(&g_game_results.valid, 0, sizeof(g_game_results) - offsetof(s_game_results, valid));
	g_game_results.sample_index = 0;
	g_game_results.event_time = (dword)time(NULL);
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		s_game_options_view const *options = g_current_game_options;

		g_game_results.round_id_low = options->id_a;
		g_game_results.round_id_high = options->id_b;
		g_game_results.variant_index = options->variant_index;
		if (g_game_results.variant_index != NONE)
		{
			s_surface_description *variant = matchmaking_hopper_get(options->variant_index);

			if (variant)
			{
				g_game_results.uses_team_parties = variant->type == _matchmaking_hopper_type_teams_party_of_team;
				long flag138 = matchmaking_hopper_is_party_limited(variant);
				*(byte *)&g_game_results.is_party_limited = (byte)flag138;
				long flag139 = matchmaking_hopper_has_teams(variant);
				*(byte *)&g_game_results.hopper_has_teams = (byte)flag139;
				char const (*names)[0x10] = variant->names;
				for (long i = 0; i < k_matchmaking_hopper_language_count; i++)
					utf8_string_to_utf16_string(names[i], g_game_results.names[i], 0x10);
			}
		}
		g_game_results.round_id_low = options->id_a;
		g_game_results.round_id_high = options->id_b;
		memcpy(g_game_results.options, options->variant_header, sizeof(g_game_results.options));
		g_game_results.position_b = options->position_b;
		memcpy(g_game_results.name, options->name, sizeof(g_game_results.name));
		for (dword i = 0; i < 16; i++)
		{
			s_game_options_player const *player = &options->players[i];
			s_game_results_player *record = (s_game_results_player *)&g_game_results.players[i];

			record->active = player->active;
			if (record->active)
			{
				memcpy(record->identity, player->identity, sizeof(player->identity));
				memcpy(&record->configuration, player->configuration, sizeof(record->configuration));
				record->address_index = (byte)game_results_find_machine((s_address_table *)&g_game_results.valid, player->address);
				if (record->address_index == 0xff)
					record->address_index = (byte)game_results_add_machine((s_address_table *)&g_game_results.valid, player->address);
			}
		}
		g_game_results.team_mode = g_game_results.variant_flags & 1;
		if (g_game_results.team_mode)
		{
			for (dword i = 0; i < 16; i++)
			{
				s_game_results_player *record = (s_game_results_player *)&g_game_results.players[i];

				if (record->active)
				{
					long team = record->configuration.team_index;

					if (team != NONE && !g_game_results.teams[team].active)
					{
						s_input_entry *entry = &g_game_results.teams[team];

						entry->active = true;
						entry->standing = 0xff;
						entry->value = 0;
						memset(entry->identity, 0, sizeof(entry->identity));
						/* an entry is three rows of four shorts; unknown04 is the third short of its first row */
						long row = team * 3;
						entry->matchmaking_rating = NONE;
						((short (*)[4])g_game_results.teams)[row][2] = NONE;
						if (g_game_results.uses_team_parties && memcmp(record->configuration.team_identity, g_network_empty_identifier, sizeof(g_network_empty_identifier)) != 0)
						{
							memcpy(entry->identity, record->configuration.team_identity, sizeof(entry->identity));
							entry->matchmaking_rating = record->configuration.matchmaking_rating;
							((short (*)[4])g_game_results.teams)[row][2] = record->configuration.matchmaking_level;
						}
					}
				}
			}
		}
		bool local_host = results_machine_is_host(g_transport_and_bandwidth_globals.hardware_address);
		for (dword i = 0; i < 16; i++)
		{
			s_input_address *address = &g_game_results.addresses[i];

			if (address->data[6])
			{
				bool host = results_machine_is_host(address->data);

				address->data[8] = host;
				address->data[9] = host;
				if (local_host)
				{
					if (host)
						address->data[7] = true;
					else
						address->data[7] = results_machine_is_connected(address->data);
				}
				else if (host)
					address->data[7] = results_machine_is_connected(address->data);
				else
					address->data[7] = false;
			}
		}
		g_game_results.valid = true;
		if (g_current_game_options->mode != 4)
		{
			g_game_results.enabled = true;
			g_game_results.locked = false;
			game_results_rearrange_players();
			game_results_mark_active_teams();
		}
	}
}


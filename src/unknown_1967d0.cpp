// @flags /O2 /Ob1 /Gr
/* UNKNOWN_1967D0.CPP: game speed (the input recording: counter clamps, the
   snapshot of the input state into a record, and the packet codecs that
   write a record's changes into a bit stream and merge them back) */

#include "unknown_11c920.h"
#include "globals.h"
#include "bitstream.h"
#include "input_record.h"
#include <string.h>
#include <time.h>
#if GAME_BUILD
#include "game_results_object.h"
#endif

s_counter_bits g_46ddc0[86] =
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
#if GAME_BUILD
s_input_address (&g_51e8d4)[16] = g_game_results.addresses;
#else
s_input_address g_51e8d4[16];
#endif

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// @retail 0x001967d0
void function_1967d0(long a, long c, long b, long delta)
{
	if (g_510ca0 && !g_510ca1)
	{
		long minimum = g_46ddc0[b].minimum;
		long maximum = g_46ddc0[b].maximum;
		if (a != NONE)
		{
			s_input_counter *counter = &g_511bf4.all[a * 0x1b5 + b];
			counter->value = PIN(counter->value + delta, minimum, maximum);
		}
		if (c != NONE)
		{
			s_input_counter *counter = &g_511bf4.counters[0][c * 0x2d + b];
			counter->value = PIN(counter->value + delta, minimum, maximum);
		}
	}
}

// @retail 0x001968b0
void function_1968b0(long a, long c, long b, long value)
{
	if (g_510ca0 && !g_510ca1)
	{
		long minimum = g_46ddc0[b].minimum;
		long maximum = g_46ddc0[b].maximum;
		if (a != NONE)
		{
			s_input_counter *counter = &g_511bf4.all[a * 0x1b5 + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
		if (c != NONE)
		{
			s_input_counter *counter = &g_511bf4.counters[0][c * 0x2d + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
	}
}

// @retail 0x00196960
long function_196960(long a, long b, long c)
{
	long result = NONE;
	if (a != NONE)
		result = g_511bf4.all[a * 0x1b5 + b].value;
	if (c != NONE)
		result = g_511bf4.counters[0][c * 0x2d + b].value;
	return result;
}

// @retail 0x00197360
void function_197360(s_input_record *record)
{
	memset(record, 0, sizeof(*record));
	record->flag1 = g_511020.flag;
	if (record->flag1)
		record->value4 = g_511020.value;
	byte flag8 = g_511028.flag;
	record->flag8 = flag8;
	if (flag8)
		record->valuec = g_511028.value;
	record->flag0 = g_510cb1;
	memcpy(record->devices, input_device(0), sizeof(record->devices));
	memcpy(record->groups, &g_511bf4, sizeof(g_511bf4));
	memcpy(record->entries, g_511a74, sizeof(record->entries));
	memcpy(record->addresses, g_51e8d4, sizeof(record->addresses));
}

// @retail 0x00197480
void function_197480(s_bitstream *stream, s_input_counter *counters, long count, s_counter_bits *ranges)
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

// @retail 0x00197590
bool function_197590(s_bitstream *stream, s_input_counter *counters, long count, s_counter_bits *ranges)
{
	bool result = true;
	long i;
	for (i = 0; i < count; i++)
	{
		counters[i].flag = stream_read_bit(stream);
		if (counters[i].flag)
		{
			long value = function_1959c0(stream, ranges[i].bits) + ranges[i].minimum;
			result = result && value <= ranges[i].maximum;
			counters[i].value = value;
		}
	}
	return result;
}

/* writes an update (198540) into the bit stream */
// @retail 0x197680
void function_197680(s_bitstream *stream, void *results)
{
	s_input_update *update = (s_input_update *)results;
	long i;
	long j;

	stream_write_bit(stream, update->flag0);
	if (update->flag0)
		function_1955d0(stream, &update->value4, 32);
	stream_write_bit(stream, update->flag8);
	if (update->flag8)
		function_1955d0(stream, &update->valuec, 32);

	for (i = 0; i < 16; i++)
	{
		s_device_update *device = &update->devices[0][i];

		stream_write_bit(stream, device->changed);
		if (device->changed)
		{
			stream_write_bit(stream, device->full);
			if (device->full)
			{
				function_1955d0(stream, &device->view, sizeof(device->view) * 8);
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
				function_1955d0(stream, &entry->entry, sizeof(entry->entry) * 8);
			}
			else
			{
				stream_write_bit(stream, entry->entry.active);
				stream_write_checked(stream, (char)entry->entry.unknown01 + 1, 5);
				function_195720(stream, entry->entry.value & 0xffff, 16);
			}
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_counter_group_update *group = &update->groups[i];

		stream_write_bit(stream, group->flag0);
		if (group->flag0)
			function_197480(stream, group->first, 45, g_46ddc0);
		stream_write_bit(stream, group->flag1);
		if (group->flag1)
			function_197480(stream, group->second, 32, &g_46ddc0[54]);
		for (j = 0; j < 45; j++)
		{
			stream_write_bit(stream, group->entries[j].flag);
			if (group->entries[j].flag)
				function_197480(stream, group->entries[j].counters, 7, &g_46ddc0[45]);
		}
	}

	for (i = 0; i < 16; i++)
	{
		for (j = 0; j < 16; j++)
		{
			s_pair_update *pair = &update->pairs[i][j];

			stream_write_bit(stream, pair->flag);
			if (pair->flag)
				function_197480(stream, pair->counters, 2, &g_46ddc0[52]);
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_counters_update *counters = &update->counters[i];

		stream_write_bit(stream, counters->flag);
		if (counters->flag)
			function_197480(stream, counters->counters, 45, g_46ddc0);
	}

	for (i = 0; i < 16; i++)
	{
		s_address_update *address = &update->addresses[0][i];

		stream_write_bit(stream, address->flag);
		if (address->flag)
		{
			function_1955d0(stream, address->address.data, 48);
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
	long value = function_1959c0(stream, 16);

	if (value & 0x8000)
		value |= 0xffff0000;
	return (short)value;
}

/* reads an update (197680) from the bit stream; false when a counter is out
   of its range or the stream ran out */
// @retail 0x197d80
byte function_197d80(s_bitstream *stream, void *results)
{
	s_input_update *update = (s_input_update *)results;
	bool success = true;
	long i;
	long j;

	memset(update, 0, sizeof(*update));
	update->flag0 = function_1957d0(stream);
	if (update->flag0)
		function_195820(stream, &update->value4, 32);
	update->flag8 = function_1957d0(stream);
	if (update->flag8)
		function_195820(stream, &update->valuec, 32);

	for (i = 0; i < 16; i++)
	{
		s_device_update *device = &update->devices[0][i];

		device->changed = stream_read_bit(stream);
		if (device->changed)
		{
			device->full = stream_read_bit(stream);
			if (device->full)
			{
				function_195820(stream, &device->view, sizeof(device->view) * 8);
			}
			else
			{
				device->view.active = stream_read_bit(stream);
				device->view.button = (char)function_1959c0(stream, 5) - 1;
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
				function_195820(stream, &entry->entry, sizeof(entry->entry) * 8);
			}
			else
			{
				entry->entry.active = stream_read_bit(stream);
				entry->entry.unknown01 = (char)function_1959c0(stream, 5) - 1;
				entry->entry.value = stream_read_short(stream);
			}
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_counter_group_update *group = &update->groups[i];

		group->flag0 = stream_read_bit(stream);
		if (group->flag0)
			success = success && function_197590(stream, group->first, 45, g_46ddc0);
		group->flag1 = stream_read_bit(stream);
		if (group->flag1)
			success = success && function_197590(stream, group->second, 32, &g_46ddc0[54]);
		for (j = 0; j < 45; j++)
		{
			group->entries[j].flag = stream_read_bit(stream);
			if (group->entries[j].flag)
				success = success && function_197590(stream, group->entries[j].counters, 7, &g_46ddc0[45]);
		}
	}

	for (i = 0; i < 16; i++)
	{
		for (j = 0; j < 16; j++)
		{
			s_pair_update *pair = &update->pairs[i][j];

			pair->flag = stream_read_bit(stream);
			if (pair->flag)
				success = success && function_197590(stream, pair->counters, 2, &g_46ddc0[52]);
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_counters_update *counters = &update->counters[i];

		counters->flag = stream_read_bit(stream);
		if (counters->flag)
			success = success && function_197590(stream, counters->counters, 45, g_46ddc0);
	}

	for (i = 0; i < 16; i++)
	{
		s_address_update *address = &update->addresses[0][i];

		address->flag = stream_read_bit(stream);
		if (address->flag)
		{
			function_195820(stream, address->address.data, 48);
			address->address.data[6] = stream_read_bit(stream);
			address->address.data[7] = stream_read_bit(stream);
			address->address.data[9] = stream_read_bit(stream);
			address->address.data[8] = stream_read_bit(stream);
			address->address.data[10] = stream_read_bit(stream);
		}
	}

	return success && !stream_overflowed(stream);
}

// @retail 0x001984e0
bool function_1984e0(s_input_counter *current, long count, s_input_counter *previous, s_input_counter *out)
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
void __stdcall function_198540(s_input_record const *previous, s_input_record const *current, s_input_update *update)
{
	long i;
	long j;

	memset(update, 0, sizeof(*update));
	update->flag0 = current->flag1;
	if (update->flag0)
		update->value4 = current->value4;
	update->flag8 = current->flag0;
	if (update->flag8)
		update->valuec = current->valuec;

	for (i = 0; i < 16; i++)
	{
		s_device_update *local_354463 = &update->devices[0][i];
		s_input_device_view const *device = &current->devices[0][i];
		s_input_device_view const *previous_device = &previous->devices[0][i];

		if (memcmp(device, previous_device, sizeof(*device)) != 0)
		{
			s_input_device_view view;

			local_354463->changed = true;
			local_354463->view.active = device->active;
			local_354463->view.button = device->button;
			view = *previous_device;
			view.active = device->active;
			view.button = device->button;
			if (memcmp(&view, device, sizeof(view)) != 0)
			{
				local_354463->view = *device;
				local_354463->full = true;
			}
		}
		else
		{
			local_354463->changed = false;
		}
	}

	for (i = 0; i < 16; i++)
	{
		s_input_entry const *entry = &current->entries[0][i];
		s_input_entry const *local_d96427 = &previous->entries[0][i];
		s_entry_update *entry_update = &update->entries[0][i];

		if (memcmp(entry, local_d96427, sizeof(*entry)) != 0)
		{
			s_input_entry value;

			entry_update->changed = true;
			entry_update->entry.active = entry->active;
			entry_update->entry.unknown01 = entry->unknown01;
			entry_update->entry.value = entry->value;
			value = *local_d96427;
			value.active = entry->active;
			value.unknown01 = entry->unknown01;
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
		update->groups[i].flag0 = function_1984e0((s_input_counter *)current->groups[i], 45, (s_input_counter *)previous->groups[i], update->groups[i].first);
		update->groups[i].flag1 = function_1984e0((s_input_counter *)&current->groups[i][45], 32, (s_input_counter *)&previous->groups[i][45], update->groups[i].second);
		for (j = 0; j < 45; j++)
		{
			update->groups[i].entries[j].flag = function_1984e0((s_input_counter *)&current->groups[i][78 + j * 8], 7, (s_input_counter *)&previous->groups[i][78 + j * 8], update->groups[i].entries[j].counters);
		}
	}

	for (i = 0; i < 16; i++)
	{
		for (j = 0; j < 16; j++)
		{
			update->pairs[i][j].flag = function_1984e0((s_input_counter *)current->pairs[i][j], 2, (s_input_counter *)previous->pairs[i][j], update->pairs[i][j].counters);
		}
	}

	for (i = 0; i < 16; i++)
	{
		update->counters[i].flag = function_1984e0((s_input_counter *)current->counters[i], 45, (s_input_counter *)previous->counters[i], update->counters[i].counters);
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
static inline void counters_apply_1988e0(s_input_counter *counters, long count, s_input_counter const *update)
{
	long i;

	for (i = 0; i < count; i++)
	{
		if (update[i].flag)
			counters[i].value = update[i].value;
	}
}

/* applies an update to a record. The three 16-element loops are flat like 0x198540's, and every loop declares its
   own index in its header: the loop optimiser orders the terms of its strength-reduced address sums by the
   numbers of its temporaries, which follow the count of symbols made ahead of them, and retail's three sums
   (the first group loop's `[eax + edi]` and the entries block's `add edx, eax; lea eax, [edx + ecx + 0xc6c]`)
   come out only with this count */
// @retail 0x001988e0
void function_1988e0(s_input_record *record, s_input_update *update)
{
	record->flag1 = update->flag0;
	if (record->flag1)
		record->value4 = update->value4;
	record->flag0 = update->flag8;
	if (record->flag0)
		record->valuec = update->valuec;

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
			e->unknown01 = entry->entry.unknown01;
			e->value = entry->entry.value;
			if (entry->full)
				*e = entry->entry;
		}
	}

	for (long i = 0; i < 16; i++)
	{
		s_counter_group_update *group = &update->groups[i];

		if (group->flag0)
			counters_apply_1988e0(record->groups[i], 45, group->first);
		if (group->flag1)
			counters_apply_1988e0(&record->groups[i][45], 32, group->second);
		for (long j = 0; j < 45; j++)
		{
			if (group->entries[j].flag)
				counters_apply_1988e0(&record->groups[i][78 + j * 8], 7, group->entries[j].counters);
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
					counters_apply_1988e0(record->pairs[i][j], 2, pair->counters);
			}
		}
	}

	for (long i = 0; i < 16; i++)
	{
		s_counters_update *group = &update->counters[i];

		if (group->flag)
			counters_apply_1988e0(record->counters[i], 45, group->counters);
	}

	for (long i = 0; i < 16; i++)
	{
		s_address_update *address = &update->addresses[0][i];
		s_input_address *d = &record->addresses[0][i];
		if (address->flag)
			*d = address->address;
	}
}

// @retail 0x00199010
bool __stdcall function_199010(long a, long b, const void *context)
{
	long result = input_device(a)->button - input_device(b)->button;
	if (result == 0)
		result = input_device(b)->axis - input_device(a)->axis;
	return result > 0;
}

// @retail 0x00199060
bool __stdcall function_199060(long a, long b, const void *context)
{
	long result = (char)g_511a74[a].unknown01 - (char)g_511a74[b].unknown01;
	if (result == 0)
		result = (short)g_511a74[b].value - (short)g_511a74[a].value;
	return result > 0;
}

/* the sort routines (src/unknown_13dcd0.cpp); the third parameter is never read */
#include "array_sort.h"

/* lists the active devices and the active entries, each sorted */
// @retail 0x1990b0
void function_1990b0(long *devices, long *device_count, long *entry_count, long *entries)
{
	if (g_510cb0 && g_510cb1)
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

			sorter.sort_4byte(devices, *device_count, function_199010, 0);
		}

		*entry_count = 0;
		for (i = 0; i < 16; i++)
		{
			if (g_511a74[i].active)
				entries[(*entry_count)++] = i;
		}
		{
			c_array_sorter sorter;

			sorter.sort_4byte(entries, *entry_count, function_199060, 0);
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

// @retail 0x001991f0
long function_1991f0(s_address_table *table, byte const *address)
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

// @retail 0x00199250
long function_199250(s_address_table *table, byte const *address)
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


// @retail 0x1969a0
long function_1969a0(long a, long c, long b)
{
	long result = NONE;
	if (g_510cb0 && g_510cb1)
	{
		result = function_196960(a, b, c);
	}
	return result;
}

/* the results globals at 0x510cb0 hold the sixteen addresses of g_51e8d4 */
struct s_results_globals_view
{
	byte unknown0000[0xdc24];
	s_input_address addresses[16];
};

// @retail 0x199290
long function_199290(byte *results)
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

/* the machines' addresses (g_4e8c20 + 0x30) and the players' machines */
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
	s_record_pool *data = g_4e8c24;

	if (index != NONE && index >= 0 && index < data->high_water_index)
	{
		s_machine_player *player = (s_machine_player *)(data->data + data->size * index);

		if (player->salt != 0)
			return player;
	}
	return 0;
}

// @retail 0x199310
void function_199310(byte *results)
{
	s_machine_addresses machines = ((s_machine_table_view *)g_4e8c20)->machines;
	s_results_players_view *view = (s_results_players_view *)results;
	s_address_table *table = (s_address_table *)results;
	dword used = 0;
	long i;
	dword j;

	for (i = 0; i < 16; i++)
	{
		s_machine_player *player = machine_player_try_get(i);

		if (player && player->machine_index != NONE)
			view->players[i].address_index = (byte)function_199250(table, machines.addresses[player->machine_index]);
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
			view->players[j].address_index = (byte)function_199250(table, machines.addresses[player->machine_index]);
			if (view->players[j].address_index == 0xff)
				view->players[j].address_index = (byte)function_1991f0(table, machines.addresses[player->machine_index]);
		}
	}
}

#if GAME_BUILD
extern byte &g_510cb2;
extern long &g_510de0;
extern long &g_510de4;
#else
byte g_510cb2;
long g_510de0;
long g_510de4;
#endif
#include "online_round_state.h"

long __stdcall function_73b10(long a, long b);
void function_73ca0(byte *results);
void __stdcall function_b3e90(byte *results);
void function_232d77(void);

#include "unknown_157450.h"

/* the results' flag: the game has teams (0x510ddb, inside the results at 0x510cb0) */
#if GAME_BUILD
extern byte &g_510ddb;
#else
byte g_510ddb;
#endif

struct s_score_display;
void function_23f3e0(s_score_display *display, long mode, bool fallback);
long function_1587f0(long team);
void function_199460(void);
struct s_network_observer;
struct s_simulation_world_owner;
struct s_session_machine_address;
struct s_machine_address;
long simulation_watcher_find_machine(s_simulation_world_owner const *watcher, s_machine_address const *address);
long network_observer_find_channel_by_machine(s_network_observer *observer, long owner, s_session_machine_address const *address);

/* the players and teams in the order of their ranks (0x6c bytes, filled by 0x23f3e0) */
struct s_results_ranking_195ed0
{
	long players[16];
	short teams[8];
	char player_ranks[16];
	char team_ranks[8];
	short player_count;
	short team_count;
};

/* a player's record in the game results (0xa4 bytes, sixteen from 0x511034) */
struct s_results_player_195ed0
{
	bool active;
	byte address_index;
	byte unknown02[0xe];
	struct
	{
		byte unknown00[0x7c];
		char team_index;
		byte unknown7d[0x13];
	} configuration;
	char rank;
	byte unknowna1[3];
};

/* inline copies of game_engine_team_is_active (0x161e60) and of the team
   score (0x1587f0), which retail inlines here */
static inline bool team_is_active_195ed0(long team)
{
	bool result = false;

	if (function_x340af0() && team >= 0 && team < 8)
	{
		result = (function_xaee93d()->team_mask & (1 << team)) != 0;
	}
	return result;
}

static inline long team_score_195ed0(long team)
{
	long result = NONE;

	if (game_engine_statborg_inline() && function_x340af0() && team_is_active_195ed0(team))
	{
		result = game_engine_statborg_inline()->teams[team].score;
	}
	return result;
}

/* updates the game results: the active teams, the players' configurations,
   the ranks and scores, and which machines are still connected */
// score 100 (was 100): the teams flag is read before the configuration copy and address-index
// store, and the third team-score read expands where retail calls 0x1587f0.
// Earlier score 191.
// store, and the third team-score read expands where retail calls 0x1587f0. Earlier score 191.
// Shared properties type 191, typed record copy 191, conditional team index 191, nullable team
// entry 314, combined team guard 333, team read before flag 309, record reference 191,
// native counter field 191, and branch-local score stores 192.
// The flag read precedes the configuration copy, and the final score query expands. Tried:
// existing score clamp 192; separate clamp stores 147; inline score clamp 100; existing score on lower/upper
// test 223/216; statistics pointer retained 191; shared active-team query 138; reversed clamp tests 210. NOT
// kept: 100 and 138 differ at the score or active-team call boundary; 147 grows farther from retail.
// Configuration memmove 720; existing input-device view with memcpy/memmove 191/720;
// native ranking record 191; ranked-team/team-rank/player/player-rank pointer walks 223/243/209/195.
// The flag read still leads the copy in the tied forms, and the final score query still expands.
// P608: Empty-slot continue, while-tail/lookup/skip, do-while-tail/latch/skip and terminal
// inequality: 191/320/886/886/902/902/902/716. NOT kept: tied flag schedule or lost unrolling.
// Round 416: Shared absolute-slot lookup with a machine-player or byte view,
// direct or retained pool, and a retained destination each score 191. The same
// four forms with the destination getter at each access score 732. NOT kept:
// the getter forms roll the player loop and the flag read stays ahead of the copy.
// M3 lane 16 r135 (fast, plain confirmed): the clamp as the file's own PIN over team_score_195ed0 191 -> 100
// (1211 B, aligned 74 -> 67): the third expansion now runs out of inline budget at its team test, which then calls
// 0x161e60, and the per-rank g_4e9ae8 reload is retail's; retail instead calls 0x1587f0 for the whole third read.
// The flag order needs the results block at 0x510cb0 as one global (flag +0x12b, player records +0x384, address
// table +0xdc24): a compile-only screen with the flag and the records as fields of one global puts the flag load
// after the copy and the 0xff store, as retail; split globals let VC schedule it first (an escaped flag address
// does not). Also tried (fast, old base 191): the clamp as if/else statements into a long 191 (same code); the
// score helper's statistics read through 0x162030 223 (1257 B); the third call given `ranking.teams[rank]` 195; the
// rank loop's team as `short` 240 (1269 B); re-measured: PIN over 0x1587f0 192 (each read inlined, 0x161e60 and
// 0x162030 called), the shared active-team query 138 (aligned 103). Diagnostic: the file with /arch:SSE 191 (no
// change: our link inlines 0x1587f0 here and nowhere else, 0x64d70 and 0x19e1c0 call it).
// On 100: a named statistics pointer in the score helper 100 (same code); the rank counter `short` 222 (1255 B);
// the rank declared in each `for` 100 (same code); the entry fields written through the table (no entry pointer)
// 105; the team helper `__forceinline` 322 (1051 B).
// The team-mode load still precedes the player copy, and the final score call still expands.
// Statborg across both tests 107; shared mode 214; shared mask 149; statborg/mode 202; engine
// receiver 202; statborg/mask 160; statborg/mode/mask 178; shared eligibility 165; engine receiver and
// mask with both mode guards 210/215. NOT kept: the 107 form grows the frame to 0x78. The mask
// and shared-eligibility gains omit retail guards, and the final score call still expands.
// M3 lane 10 r120 (fast; control 100): the flag order was tested with the globals joined. One object for the whole
// range (0x510ca0 to 0x51e984: the kept bytes, the record's head, the players' entries, the teams' entries, the
// counters, the samples and the addresses as fields, the old names as macros) 76 here (each unrolled pass reads the
// teams flag after the copy and the 0xff store, as retail), but matched 0x196470 goes to 158: its second player loop
// then tests the NONE index on the entry pointer (`cmp eax, <entries - 0xa4>`), where retail keeps a separate
// index * 0xa4 counter in a stack slot for that test, which our compiler does only while that address lies below the
// start of the entries' own global. So retail's players' entries are not in an object that starts at or below
// 0x510fa0, and the flag (0x510ddb) cannot share their object: not kept. The head alone as one object (0x510cb0 to
// 0x511000, its address already taken here) 100 (same code; 0x196470 and the 44 other users stay matched). On that
// head object: the record pointer formed from the head's address (`&g_510cb0 + 0x384 + index * 0xa4`, diagnostic) 333
// (aligned 58: the flag after the copy as retail, but the first loop then keeps the flag in BL); the record pointer
// through a `long` cast of input_device(0) 100 (same code). Diagnostic on main's globals: the flag read as
// `*((byte *)&g_511000 - 0x225)` 373 (the flag after the copy, the address not folded). Third score read: the two
// clamp tests through the file's inline copy and the value through the existing 0x1587f0 191 (1237 B: the link
// inlines 0x1587f0 there and calls 0x161e60 and 0x162030 from it). build/r120/storage-lead holds the head-only header.
// M3 lane 5 r203 (fast with 0x196470, 0x1587f0, 0x161e60 and 0x162030, matched throughout; control 100): the first loop's
// team test through the file's inline copy 442 (1301 B: it expands there, so the inline budget is not spent before the
// rank loop); the inline team test as one `return a && b && c && d` 151 (1210 B; the second clamp read then drops its team
// test); the score helper with an early `return NONE` 170 (1225 B); the score helper `__forceinline` 100; the clamp as an
// if / else if / else chain into a long 100 (the 100s the same code). Reading: the one extra byte is the rank loop's entry
// test, where retail compares the team count's word in memory with BP (`cmp word ptr [esp + 0x82], bp`) and ours
// sign-extends it first; retail's second clamp read repeats the range and mask test (only the mask load is shared), ours
// reuses the first read's bool in BL.
// One sampled score 225; lower sample reused 190; upper sample reused 175; local bound tests
// with native final score and separate stores 192, or admitted-arm selection 191; paired team/player
// rank cursors 186/165 with indices or 186/174 with remaining counts. The final query still expands
// on the native-call forms, and the post-copy flag order remains.
// Short score through explicit bounds 191, named lower test 191, nested score validation 100,
// early unavailable score return 170, static score query 322, eligibility from the mask tests 151,
// one receiver for the score table 204, signed rank bound retained at entry 100. The teams flag
// still precedes the copy, and the in-range score call remains expanded.
// Unsigned player/team ordinals 254/153, direct guarded team-table stores 246,
// installed-team and active-team references 100/100, count-first rank comparison 100,
// admitted clamp with a shared result 177, unsigned terminal player inequality 732.
// The flag still leads the configuration copy and the final score call still expands.
// Clamp failures with rank continues and native or inline final score 192/128.
// Team ordinal read at each use 216; signed count snapshots 100; rank before the
// ranking query 104; team/rank cursors 337; signed rank sample at the store or
// before the entry lookup 100/100. The early flag read and expanded final score remain.
// M3 lane 4 r219 (fast with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH each time; control 100): the score
// helper reading its result through a private inline copy of the statistics getter, as 0x1587f0's own source does, 100;
// the score helper `__forceinline` 100 (the third read still calls 0x161e60 from inside it); the team test with an early
// `return false` 100; the score helper as three nested ifs 100; the teams flag declared `bool` 100 (all the same code);
// re-measured the early-return score helper 170. Reading: retail's second expansion repeats the range and mask tests
// (`shl eax, cl; test edx, eax; setne al`) where ours reuses the first expansion's setne result in BL, and the inline
// budget runs out one level deeper in ours (the team test) than in retail (the whole third read).
// Indexed configuration records 181, indexed configuration and player ranks 156,
// combined copied-team admission 301, rank division before team entry 100,
// rank and score through indexed team 105, short team rank ordinal 205,
// named player rank and slot 100, native in-range score with short selection 191.
// NOT kept: the early flag load remains and the native score call still inlines.
// M3 lane 11 r125 (fast with 0x196470 and 0x199310, both MATCH throughout; control 100): the records through the
// results view of g_510cb0 (players at +0x384, as 0x199310 reads them) 100 (same code: the flag is another symbol); the
// flag and the records through that view 333 (aligned 58: each pass reads the flag after the copy and the 0xff store as
// retail, but the first loop then keeps the flag in BL across the 0x161e60 calls); the same through the cast at each use
// 333 (same code); the flag, the records and the team entries (+0xdc4) through the view 328 (aligned 59: the first loop
// reloads the flag as retail, but counts down from 16 in EBX because the entries' end lies past the one-byte g_510cb0);
// the score helper reading the score through the engine getter's statborg 116 (frame 0x78); the score helper taking
// `long const &team` 296 (1077 B). Diagnostic (not keepable, an unmapped name): the flag, the records and the team
// entries as fields of one 0x1044-byte object of the view type 73 (aligned 25): everything up to the rank loop body is
// then retail's, the rank loop's `cmp word ptr [esp + 0x82], bp` included. So retail addresses the flag, the records and
// the team entries off one symbol that runs past 0x511bf4, while matched 0x196470 needs the records' symbol to start
// above 0x510fa0 (its NONE test keeps an index * 0xa4 counter); only the rank loop's inline budget is then left.
// Diagnostic on that object: 0x196470's second player loop indexing its player array as a real array member (not the
// cast entry pointer) 158 (751 B, the NONE test on the pointer again): the compiler forms `players - 0xa4` whenever it
// lies inside the symbol, array member or not, so one object for both functions does not reproduce retail.
// M3 lane 16 r147 (fast with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH; control 100): the clamp over the real
// 0x1587f0 re-measured 192 (1241 B: all three reads inlined, their nested calls kept); the score helper's team test
// through the real 0x161e60 180 (1225 B); the team helper plain `static` 180 (1225 B, the same code: its copy folds into
// 0x161e60); the score helper plain `static` 322 (1051 B: no read inlined, each calls the file's copy); a `0 <
// ranking.team_count` guard around the rank loop 161 (1210 B; the count tested as a word, but twice).
// Public score query at the lower bound, upper bound, both bounds, lower bound with
// selected value, or upper bound with selected value gives 217/203/135/223/216.
// Short return, short result local, or both gives 101/147/147.
// NOT kept: the provider substitutions grow the body. Narrow result storage reaches
// 1210 bytes but raises the score, and the teams flag still precedes the copy.
// Counter bound beside the record or after publishing its address index 100/100,
// native counter value with low-bit mask 100, bool team-mode sample 100,
// full-width lower default 177, nested inclusive score selection 165,
// inclusive upper selection with local or native interior query 100/191.
// The tied forms still load the teams flag before the copy, and the native
// interior query still inlines.
// Machine-player configuration byte span 100, typed source member 100, typed assignment or memcpy
// into the results record 100/100, returned typed copy destination 204, and shared device-view
// copies from the byte or typed member or through assignment 100/100/100. NOT kept: the
// copy and address-index write still follow the teams-flag read in the tied forms.
// m3 lane 4 r248 (fast with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH): the counter store written as the
// counter's own 15-bit field (`.value = 1`, as the file's other counter writers do) for the hand mask through a `word *`
// cast 100, the same code (`and ecx, 0x8001; or ecx, 1`): kept; with a named counter pointer 100. Both helpers with
// external `inline` linkage, alone or together, 100; the clamp's `(short)` cast dropped 100 (all the same code); the team
// test's bit folded into its condition with `result = true;` 151 (1210 B). Diagnostic (behaviour change, reverted): an
// extra guarded 0x199460 call with a team test ahead of the team loop 381 (1253 B), and the third score read still
// expands with its team test called, so the third read's expansion does not follow the inline work spent before it.
// M3 lane 2 r138 (h2m fast with 0x1587f0, 0x159460, 0x161e60, 0x162030, 0xd9640, 0x15b3a0, 0x15c550, 0x15ca10, 0x15ce70,
// 0x162060, 0x196780, 0x64d70): this file and the file of the real team test and statistics getter are both /Ob1, so
// neither can expand here; with PIN over the real 0x1587f0 (re-measured 192 at 1241 B): `inline` on 0x161e60's definition
// 489 (1338 B; 0x159460 lost), on 0x162030's 180 (1225 B; 0x1587f0, 0x159460, 0x15b3a0, 0x15c550, 0x162060 lost), on
// both 442 (1301 B); `inline` on 0x1587f0's own definition 192 and a forced-inline declaration of it here 192 (both the
// same code as the plain call). Body unchanged.
// M3 lane 2 r140 (h2m fast with 0x196470, 0x1587f0, 0x161e60, 0x162030, all MATCH; control 100): the team loop's counter
// `short` in its own `for` with the player loop's `long` 205 (1242 B); the reverse 175 (1223 B); both `short` 222 (1255
// B); the clamp as an if / else-if chain over one sampled score, the value read again, 220 (1257 B); the first team loop's
// entry named once for the test and the store 100 (same code). Diagnostic (width cast, not keepable): `(short)rank <
// ranking.team_count` 149 (1210 B: the entry test is retail's `cmp word ptr [esp + 0x82], bp`, but the latch compares
// words too where retail sign-extends). Retail's own 0x1587f0 calls 0x161e60 and 0x162030, so its two full expansions
// here and the called third read fit one score call expanded by site frequency. Body unchanged.
// m3 lane 4 r251 (H2M_FAST with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH; control 100): the rank loop's test
// written count first 100 (same code); the score store ahead of the rank store 109; a `short` counter for the team-rank
// loop alone 205 (1242 B, a pointer walk); the counter initialised at its declaration 104 (its zero then serves the
// ranking call's `push 0`, the guard still sign-extends where retail compares the word with the zeroed counter); the
// ranking aggregate in the outer block 100 (same code).
// M3 lane 11 r159 (h2m fast with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH; control 100): the team-rank
// loop's bound as a named `short` or `long` local for its test 100/100 (same code: the copy folds, the entry test still
// sign-extends where retail compares the word with BP); that loop as a `while` with the increment last 163 (the counter
// moves to EDI, the entry test unchanged); as `if (0 < count) do ... while (++rank < count)` 156 (1210 B: the entry test
// becomes a word test of AX but the count is spilled for the body); the team test reading the team mask into a named
// local 100 (same code); re-measured the team read at each use (no `team` local) 216. Body unchanged.
// M3 lane 2 r144 (h2m fast with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH unless noted; control 100, aligned
// 58). Mixed views, the first loop left on g_510ddb and g_511a74: in the player loop the flag and the record through a
// view of the results record at g_510cb0 (flag +0x12b, players +0x384) 333 (aligned 55: all four unrolled passes read
// the flag after the copy and the 0xff store as retail, but the first loop then holds the flag in BL, loaded ahead of
// the loop and stored after it); the flag alone through the view 333 (aligned 63, the same first loop); the record
// alone through the view 100 (same code: the copy does not reach g_510ddb); flag, record and that loop's team entry
// through the view 333 (aligned 55). So the first loop reloads the flag only while the player loop reads the same
// symbol. Diagnostic, reverted (an undefined stand-in object of 0x510cb0's record with the flag, the players and the
// team entries as fields, used by this function and by 0x196470 in place of g_510ddb, input_device() and g_511a74):
// 76 here, 0x196470 158 (751 B), as lane 10 r120 measured; under it 0x196470 differs from retail only in the player
// loop's NONE test (`cmp eax, players - 0xa4` for retail's index * 0xa4 counter in a stack cell), and its device
// pointer formed by byte arithmetic from the record's address, through a file-local inline taking the record pointer,
// through a `dword` cast of the record's address, or per pass from the players member 158 each (same code), through a
// file-local const pointer 133 (760 B, the pointer is loaded). No form of 0x196470 found keeps its counter once the
// players lie more than 0xa4 bytes into their symbol, so the one-object record stays a lead. Diagnostic sweep of the
// local count (1 to 8 unused initialised longs at the top) 100 each, the same code.
// Early results return 100; address cursor 155; unused-address continue 100; local-address continue 100;
// shared world receiver 100; connectivity from the channel predicate 165; selected channel 141;
// shared connectivity store 131. NOT kept: the flag still precedes the copy, and the shared store
// joins branches that have distinct stores in retail.
// Separate rank ordinals 100; team count difference or both count differences 207/225;
// typed rank receivers 100; short team with direct rank stores 229; nonnegative team count 188;
// inactive-team continue 100; copied member and typed team receiver 301. The teams byte still
// precedes the copy in the tied forms, and the selected score query still expands.
// Copied team held as char, signed char, short or int 299/299/331/100;
// widened after admission from char or short 299/331; field at both uses 301;
// char with named presence 299. NOT kept: the copy still follows the flag read.
// Combined sentinel and inactive-team decision with char, short or long
// 274/295/329. NOT kept: all grow the player loop and retain the early flag read.
// M3 lane 4 r260 (h2m fast with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH unless noted; control 100,
// aligned 45; body unchanged). Retail's rank loop, read row by row: the first score read expands 0x1587f0 with the team
// test and the statistics getter inside it; the second expands it again and repeats the team's range and mask tests
// (only the engine pointer, the running flag and the mask word are reused); the third is `call 0x1587f0`; the entry test
// is `cmp word ptr [count], bp` with the zeroed counter. Diagnostic (a build setting, reverted): the callee file of
// 0x161e60 and 0x162030 without /Ob1 and the clamp over the real 0x1587f0 442 (1301 B), and 0x1587f0 37, 0x159460 198,
// 0x15b3a0 143, 0x15c550 155, 0x64d70 220: the link then expands the two everywhere, so retail's are not plain
// expandable functions. The third read follows the site's estimated frequency: with one more enclosing test around
// the rank loop it becomes retail's `call 0x1587f0` (the clamp's tests through the file's copies and its value through
// the real function, in `if (0 < ranking.team_count)`: 173 at 1197 B on main, 149 on lane 12's results view; the
// counter zeroed ahead of the guard 150; the guard as `rank < count` 144, aligned 39; the clamp over the real function
// in the guard 177 / 154; the file's copies in the guard 161 / 148), but the second read's team test then becomes a
// call as well, where retail expands it. Without the guard both expand (the mixed clamp 191 at 1237 B, 167 on the
// view). A guard with a do-while inside (`if (0 < count) do ... while (++rank < count)`) keeps the plain loop's level:
// the third read expands again (160, and 132 at 1210 B with the file's copies). Diagnostic guards that halve less
// (`a || b`, `!(a && b && c)` of folding tests) leave the third read expanded (184, 194). So retail's sites need the
// third read below the real function's level while the second read's nested team test stays above its own, a window
// between the plain loop and one full extra test that none of these forms hits. Lane 12's results view re-measured 76
// (aligned 37).
// Separate score-table and mode admission 163, admitted score returned directly 170,
// native short score field 100, native mask and bit locals 100. Nested connectivity
// guards 165, initial machine-admission result 141, shared local-address marker 136,
// connectivity assigned by guard arm 141. The teams flag still leads the player copy.
// Read the source team inside mode guard, after address publication, after copy or before copy:
// 295/297/297/150 with either memcpy or typed assignment. NOT kept: all regress.
// The teams flag still leads the copy and the final score query still expands.
// M3 lane GB round 5 (fast with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310 all MATCH; control 100, al=71, mask=49):
// nested outer guards 100, with native value arm 191; nested if inside team_is_active_195ed0 100, 3-level nested if 151 (1210 B);
// team range before function_x340af0 102; function_x340af0 before statborg 169 (1221 B); inner-flipped <= 0x7fff PIN
// inline/mixed/native 100/191/192; if/else-if/else stores with native else 192; nested >=0/<=0x7fff with native innermost 211;
// statborg local with native value arm 191; team_count != 0 guard inline/mixed 161 (1210 B)/173 (1197 B). Diagnostics (reverted):
// dropping /Ob1 on this TU (native/current) 192/100 (same code), #pragma inline_depth(1) 100. Body unchanged.
// Configuration receiver from the existing entry's active member 100, word-sized team rank
// with/without signed count sample 160/160, one-based comparison 187. Inclusive negative/upper/
// both score boundaries 101/100/101, both with the native query on admission 191.
// NOT kept: the ties leave the flag read early and the other forms grow the body or raise the score.
// M3 lane 11 r169 (h2m fast with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100). The team
// test's mask written bit first, the mask word or the bit in a named local, the clamped score in a named local stored
// after, the team rank in a named local: 100 each (same code). Diagnostics (byte offsets off the results block, not
// keepable): the flag read as the block's byte +0x12b in both loops 100 (the same code as main: the player loop still
// reads it ahead of the copy); in the player loop only 333 (the player loop unchanged, the first loop then carries the
// flag in BL from ahead of the loop to a store after it). So the first loop reloads the flag only while its references
// form one web with the player loop's; retail's player-loop read after the copy needs the record stores to reach the
// flag, which splits that web unless the first loop's own team-entry stores reach it too (r125's 328 form).
// Signed-byte team/player/both rank ordinals 181/165/196, with matching signed
// count snapshots 181/165/196. Separate unsigned bytes 198, shared signed byte 196.
// NOT kept: narrow team ordinals compare to an immediate and add a byte spill
// where retail uses BP. The early teams load and final score call still differ.
// Address reset before copy 150; counter before copy, between copy and address,
// or before teams update 378/376/376; address reset after teams update with
// either counter order 276/276; counter-address-copy or address-counter-copy
// 329/329. NOT kept: early counters cache the teams byte, and the address-first
// form hits retail length while reading the teams byte before the copy.
// M3 lane 12 r193 (H2M_FAST with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH; control 100): the score helper
// taking a `short` team 171 (1225 B); the score sampled once into a named local ahead of the rank store, re-measured
// 210 (1161 B); the teams flag with internal linkage 100 (same code: the copy still does not reach it); the team test's
// bool as a `? true : false` of the masked bit 100 (same code); the score helper's failure value set in an else arm
// 170 (1225 B). Body unchanged.
// M3 lane 2 r157 (h2m fast with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100): the score
// helper with an early return of the score and NONE last 170 (1225 B); the team loop's test written `ranking.team_count
// > rank` 100 (same code: the entry test still folds to `movsx; test`); in the player loop the copied team read ahead of
// the flag test 281; re-measured the address index stored ahead of the copy 150 (1210 B); the player loop's team entry
// written through the table at each use (no entry pointer) 246 (1243 B). Body unchanged.
// M3 lane 11 r176 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100): the
// rank loop's team entry bound by reference 100, the clamped score cast to `word` 100 and the player loop's flag test
// as `!= 0` 100 (same code each); the copied team index as a `char` 299; the rank loop's team as a `short` 227
// (1259 B). Body unchanged.
// GB35 (10 valid fast trials + 1 pragma diag with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310 all MATCH; control
// 100 at 1211/1210 B, +0xc; body unchanged): `((team_mask >> team) & 1) != 0` 160; flat `team_is_active` inside
// `team_score_195ed0` 228 (1145 B, all 3 inline); nested `if (sb)` in `team_score_195ed0` 100; `game_engine_get_statborg`
// in `team_score_195ed0` 223 (1257 B); separate `entry->value` stores (inline / native 3rd) 128 (1221 B)/192 (1237 B);
// early-return `team_is_active_195ed0` 100; hoisted `records = input_device(0)` base 181; `team_rank` before `entry` +
// `(short)` PIN bounds 100; explicit `bool active` inside `team_score_195ed0` 322 (1051 B, all 3 outline); diag
// `#pragma auto_inline(off)` around `0x195ed0` with native 3rd arm 191 (1237 B: LTCG still auto-inlines 0x1587f0).
// M3 lane 13 r172 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH each run; control 100,
// aligned 67, with registers and stack offsets masked 45; body unchanged). Reading of the rank loop: between the first
// two score reads retail shares only loads (the mask word, the running byte, the statistics pointer) and computes again
// whatever depends on the team (`lea eax, [ecx + ecx*8]` with a scaled index in each read, the range tests, `shl; test;
// setne`), where ours keeps team * 18 and the team test's bool in registers. That split appears as soon as each expansion
// gets its own copy of the team, which a converting argument gives: the rank loop's team as a `short` local 227 (1259 B,
// masked 50: both reads are then retail's shape, but the team sits in ESI because our third read still expands and calls
// 0x161e60); both helpers taking a `short` 166 (1193 B, masked 37); the team test alone taking a `short` 180 (1225 B);
// the argument written `ranking.teams[rank]` 216 (1257 B: the same split, the team loaded again in the second read). The
// entry test `cmp word ptr [count], bp` comes from a test of the zeroed counter ahead of the loop: `rank = 0; if (rank <
// ranking.team_count) for (; ...)` 165 (1197 B, masked 37; it repeats the loop's own test, so match-only), and that guard
// also turns the third read into a call (of the file's copy, which takes the team in EBX and so is not folded into
// 0x1587f0) while the second read's team test becomes a call too. On the guard: the `short` team 154 (1210 B, masked 39),
// with the score helper taking a `short` 216 (1157 B), with the team test taking a `short` 167 (1195 B, masked 36), with
// both 212 (1161 B); the third read through the real 0x1587f0 with the `short` team 180 (1193 B, masked 40), with the
// `long` team and an early-exit score helper 168 (1195 B, masked 38). The score helper as `if (!a || !b || !c) return
// NONE;` on the guard and the `short` team 174 (1226 B: the third read expands again and the second read's team test
// stays a call), its condition as `!(!a || !b || !c)` 154 (same code as the `&&` chain); the score helper reading its
// value through a file-local copy of the statistics getter 100, on the guards 161 / 165 (same code each). Guards: `if
// (ranking.team_count > 0)` around the loop 161 (1210 B, re-measured), with a do-while inside 156 (re-measured).
// Team-test spellings: `return (a && b && c) ? bit : false;` 83 (1210 B, first difference +0xa5) and `return !(a && b
// && c) ? false : bit;` 83 (same code): NOT kept, a length coincidence (the mask test becomes `and; neg; sbb; neg` where
// retail has `test; setne`, the second read loses its team test, and the masked count rises 45 -> 47); the bit as `? :`
// of an int 151, the shifted mask in the ternary 182 (1189 B), the ternary into a named bool 100, if / else assignment
// 100, `if (!(a && b && c)) return false; return bit;` 100, the range test as a file-local inline 100 (same code each),
// `result = running; if (result) result = range && bit;` 151 (1210 B). On the ternary: the `short` team 242 (1269 B), the
// guard 157, both 156, the score helper taking a `short` 183. The team entry written through the table at each use,
// re-measured 105. Left: the third read's expansion (ours expands 0x1587f0's copy wherever the second read's team test
// still expands) and the flag read ahead of the copy.
// M3 lane 16 r208 (fast screen with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH; control 100): a `team_count >
// 0` guard around the rank loop with the team test helper `__forceinline` (so the guard cannot outline the second
// read's team test) 308 (1065 B: the score reads are then calls); the record pointer formed ahead of the machine-player
// lookup 100; `rank` declared ahead of the ranking aggregate 100; the player-rank loop's record named 100 (the 100s
// the same code); the first loop setting the teams flag ahead of the team entry's flag 107. Body unchanged.
// DL281: The teams read still precedes the copy and address-index store. Publish activity twice 321,
// skip inactive teams 321, typed channel 100, typed watcher 100, both 100, channel state as result 116
// (1210 bytes), address comparison as both output bytes 139, machine-address record alone or with typed channel 100.
// A player-record operation for the configuration copy and address reset scored 100, or
// 281 returning the copied team. Team registration alone or with the copy/reset scored
// 100/100. Owning the destination lookup and active counter scored 905, and owning the
// player lookup as well scored 938. Team-ID and player-place cursor walks scored 200/177,
// both 206. Publishing rank and score together from team/place or table/ordinal scored
// 100/192/191 for either interface with local, native or mixed score queries.
// The tied forms retain the early teams-byte load and the expanded third score query.
// M3 lane GA r48 (10 untried fast trials + 2 inline_depth diagnostics with 0x196470, 0x1587f0, 0x161e60, 0x162030,
// 0x199310 all MATCH; control 100 at 1211/1210 B, +0xc, al 67, mk 44; body unchanged): PIN bounds written `lo > v`
// and `hi < v` on inline/native/mixed score reads 100/100/192/191 (same code on inline, native still expands
// 0x1587f0 with +0x7 at 1241 B); real s_input_device_view copy 100; g_511bf4.all[index * 0x1b5] counter 100;
// `(short)` cast inside PIN 101 (1212 B); `(short)` bounds with native arm 3 191; `rank != ranking.team_count` 100
// (al 69, mk 46); `short` team_is_active + statborg local + native arm 3 198 (1241 B, al 107). Diagnostics:
// `#pragma inline_depth(2)` on inline/native 100/192 (same code). Still blocked on g_510cb0 vs 0x196470 and arm 3
// LTCG inline threshold.
// M3 lane GB r46 (19 untried fast trials + 1 diag across 2 batches with 0x196470, 0x1587f0, 0x161e60, 0x162030 and
// 0x199310 all MATCH throughout; control 100 at 1211/1210 B, +0xc, al 71, mk 50; body unchanged): ternary
// `team_score_195ed0` 95 (1211 B, al 63, mk 50: matches `bl` for `function_x340af0()` and `test edx, eax` in arm 1,
// under keep bar; same with `statborg` local, negated `||`, split early-return `team_is_active_195ed0`, or diag
// `#pragma inline_depth(3)`; with both ternary 113 at 1210 B; with native arm 3 191); `rank <= ranking.player_count
// - 1` 90 (1210 B, length coincidence via `dec esi; js`, al 74/mk 53, NOT kept); `rank <= ranking.team_count - 1`
// 168 (both 168); nested early-return `team_score_195ed0` 163 (1210 B); split early-return or unsigned-shift
// `team_is_active_195ed0` 100 (same code); upper-first clamp (`> 0x7fff` before `< 0`) inline/native-3rd 248/263;
// `!= 16` loop bounds 749 (773 B, unrolling lost); swapped `memcmp` args 101; direct `connected = ...` 165;
// `team_is_active_195ed0` tested first 180; extra `engine` check in `team_score_195ed0` 234.
// M3 lane 11 r192 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100, aligned
// 67, masked 45): the score helper taking a `short` team (the team test `long`) 171 (1225 B, aligned 60, masked 41);
// the first loop's team entry through a pointer for its test and store 100 (same code); the outer test as an early
// `if (!g_510ca0 || g_510cb1) return;` 100 (same code); the score read once into a local for the clamp 225 (1148 B);
// the rank loop's entry written through the table at each use 105. Left: the teams flag read ahead of the copy
// (the results block modelled as one global) and the third score read's inline decision. Body unchanged.
// M3 lane 1 r192 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100, masked
// 45): the score helper as one ternary with the team test as one ternary 113 (1210 B, masked 56); the score helper ternary
// with the rank loop's team as a `short` 216 (1257 B); the team test alone as `return a && b && c ? (mask & bit) != 0 :
// false;` 83 (1210 B, first +0xa5, masked 45: the same code as the listed `? bit : false` form, the mask test as `and;
// neg; sbb; neg`); the score helper ternary with an early-return team test 95 (the same code as the ternary alone); with
// the team test taking a `short` 172 (1221 B). Body unchanged.
// M3 lane 7 r257 (h2m fast with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100, aligned 75):
// the rank loop's bound read through `short const &team_count` 100 (same code); the ranking reached through a pointer to
// it for the call and the loop 184 (1225 B); the score helper's team passed through a `long const &` 100 (same code);
// the rank stored through the table with the entry pointer named after it 105 (1213 B); the score helper as one ternary
// with a `team_count > 0` guard around the rank loop 209 (1245 B); the ternary alone re-measured 95 (aligned 67). The
// flag order is an alias fact: the record pointer is known to address g_511000, so the flag read is hoisted above the
// copy; retail's reads stay behind it because the flag, records and team entries are one object there. Body unchanged.
// M3 lane 4 r294 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100,
// register-masked aligned 45). Forms: the team-rank loop as a `while` with the increment at the end 163 (1213 B); its test
// written count-first 100; the machine player declared in the `if` condition 100; the address index cleared with a
// `(byte)NONE` 100 (the 100s the same code); the team test reading the record's team index again 301. Diagnostic
// (removed): the player loop's flag read through the results block's address 333: the load is still hoisted above
// the copy, so an indirect spelling of the flag on a known base does not give retail's order. Body unchanged.
// M3 lane 12 r221 (reduced-image screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control
// 100): the teams flag read in the player loop through a `byte const &` bound ahead of the loop 100, through a `byte
// const *` to it 100 (both the same code: the load still rises above the copy); the records through a pointer to the
// first record indexed per player 181; the address-index store ahead of the copy 150 (1210 B); the copy's source as
// `byte const *` 100 (same code). Body unchanged.
// M3 lane 4 r302 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100). LEAD,
// HELD as a patch (a byte match in the fast and the plain check, but it models only part of the results block as one
// object): both file-local helpers `__forceinline`, the clamp's two tests through the file's score copy and its value
// through the existing 0x1587f0 (retail's `call 0x1587f0`, the team in EDI), the rank loop's team as a `short` (each read
// then tests the team again, as retail), and the zeroed counter tested once ahead of the loop (`rank = 0; if (rank <
// ranking.team_count) for (; rank < ranking.team_count; rank++)`, match-only: it repeats the loop's own test, but it
// halves the site frequency so the third read stays a call, and it gives retail's `cmp word ptr [count], bp` entry) 24
// at 1210 B: the whole rank loop is then retail's, and the 24 rows left are the teams flag read ahead of the copy in the
// four unrolled passes. On that form, the flag, the sixteen records and the sixteen team entries as fields of one
// object (a stand-in used only here, 0x196470 left on input_device()) give 0: MATCH, with 0x196470 and the other four
// still matching. Parts alone: the two `__forceinline` helpers with the mixed third read 191 (1237 B); plus a `0 <
// ranking.team_count` guard 141 (1210 B); guard and `short` team 49 (1212 B, two entry tests); the `short` team without
// a guard 240 (1269 B); the 24 form without `__forceinline` 180 (1193 B), with a `long` team 147 (1196 B); the loop as a
// `while` with `rank++` last 240; an `if (ranking.team_count)` guard 49. Diagnostics on the 24 form: the records as an
// unknown-bound array of their own 24 (distinct symbols never alias here); the copy through a file-local memcpy wrapper
// 756 (764 B, the player loop rolls). So the flag order needs the flag and the records in one object, which retail's
// 0x196470 rules out for a whole-block model (its NONE test keeps an index * 0xa4 counter because records - 0xa4 lies
// outside the records' own symbol there). Body unchanged.
// M3 lane 12 r227 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH each time; control
// 100, aligned 67 of 341). The player loop's record as a cursor started at the first record and advanced with the
// index 744 (777 B: the loop is no longer unrolled); the record indexed from the first record
// (`&((...)input_device(0))[index]`) 100; the record formed ahead of the machine player lookup 100; the pass's copy,
// 0xff store and team block as a file-local inline helper taking the record and the player 100 (the 100s the same
// code: the flag load still rises above the copy); the team index read ahead of the flag test (diagnostic) 281; the
// team-rank loop as `if (ranking.team_count > 0) { rank = 0; do ... while (++rank < ranking.team_count); }` reading
// the count from the ranking each time 156 (1210 B, as the listed form with a count local); the flag test and the
// NONE test in one condition 301 (as listed). Reading of retail 0x196470's second player loop, which rules the
// one-object model out: it keeps three induction values for the one index (EBP the index, a stack counter of index *
// 0xa4 tested against -0xa4 for the lookup's NONE test, and the device pointer tested `>= 0x511044` for its
// not-negative test), so retail forms the pointer bound at the first device but not the one 0xa4 below it. Body
// unchanged.
// Four-player rows with absolute slot bounds scored 664, row and column indices 324, a destination row base 216,
// and a record-address walk 601. Resolving all four players before copying scored 389. Deferring the team and counter
// writes scored 348, staging team indices 349, and deferring only the counter writes 387. The 216 form still loads
// the teams byte before each copy and expands the third team-score read.
// M3 lane 13 r194 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310; control 100; body
// unchanged). LEAD, HELD as a patch (lane 13's held patch of round 194), a byte match here that keeps 0x196470
// matched: the results from 0x510cb4 to 0x511bf4 as one object in the shared header (the teams flag, the two session
// values, the two totals, the input devices and the teams' entries as members, the old names as macros onto them,
// their separate definitions removed), lane 4 r302's forms in this function, and 0x196470's second player loop
// reaching its device through a pointer formed from the object's own address plus index times the device size,
// the device a member 0x380 further (`row->device`). Full check of that tree: 12573 matched, nothing lost, gained
// this function and the layout-dependent 0x41640. HELD because the object models only part of the block (the three
// leading bytes, the enable bytes, the counters, the samples and the addresses stay separate globals: coordinator
// 2026-11-27), because 0x196470's body is another lane's, and because its pointer form needs a ruling.
// Why every earlier one-object model cost 0x196470 its match, measured in a standalone compile of a reduced copy
// of both loops: the compiler moves the lookup's `index == NONE` test onto the device pointer only when that pointer
// variable's own definition, taken at index -1, still lies inside its symbol (a definition 0xa3 bytes in keeps the
// separate index-times-size counter, 0xa4 loses it); member offsets added at each use do not count. Retail keeps
// the counter, so its device pointer is defined less than one device into its symbol, and with the players 0x380
// into the object only a pointer defined at the object's start does that. Forms that did not keep the counter
// there: nested members, a base type, an overlaid type, an inline member function, an inline accessor, a negative
// index from a later member (that address is not folded: `mov; sub`); a constant pointer or an extra use of the
// scaled index keeps the counter but puts all three tests on it, where retail has only the NONE test there.
// Nothing but one symbol holds the flag read behind the copy: a volatile flag, a one-trip loop, identical if/else
// arms, an inline helper with its own test and an escaping separate flag object all leave it ahead of the copy; a
// record pointer loaded from memory holds it only when the flag's own symbol has its address taken, and retail's
// record addresses are constants.
// Forms on main's globals this round: lane 4 r302's form re-measured 24 (1210 B); on it, the records through a
// file-local pointer variable 210 (1226 B: the pointer is loaded and the flag read still rises above the copy),
// through a file-local constant pointer 182 (1210 B: folded, the pass base one record later), through a file-local
// reference to the sixteen records 210, through a pointer variable with external linkage 210 (the 210s the same
// code). Diagnostics (a stand-in object for the flag, the records and the team entries used by both functions):
// 0x196470 with its plain device pointer 158 (as lanes 10 and 2 measured), with the far pointer MATCH, 0 here in
// both; the far pointer on main's globals leaves 0x196470 MATCH (the same code) and this function at 100.
// M3 lane GB r62 (20 untried fast trials across 2 batches with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310,
// 0x199460 and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged): on the unguarded
// short-team forceinline mixed-3rd-arm base (240), nested outer guards, early outer return, if/else-if/else into a
// local, score-only forceinline, ternary score (forceinline or plain), and inner-flipped <= 0x7fff all keep arm 3
// inlined at 240 (1269-1273 B); direct if/else-if/else stores 245 (1275 B); if (>= 0) ternary 283 (1317 B);
// active-only forceinline 221 (1149 B, outlines arms 1 and 2); direct ranking.teams[rank] 230; guarded do-while
// diagnostic 242 (1273 B, arm 3 still inlined); short-returning forceinline score 220 (1257 B). On main: split
// statborg if + ternary score 170 (1225 B); ternary score + nested active 95 (1211 B, same code as ternary alone);
// short-returning ternary score 160 (1210 B); native PIN over 0x1587f0 with short team 135 (1225 B, frame 0x78);
// MIN(MAX(...)) / MAX(MIN(...)) inline or native 327/277/314.
// Lane AO r11 (fast with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100): the player-rank
// index as `(word)` 148 (1210 B); the team-rank loop's `++rank` 100 and the player-rank loop's 100 (same code); the flag
// and team tests as one condition with the team read at each use 301; with the `(word)` index 304; the rank declared at
// the team-rank loop 100 (same code); the team rank divided into a named local ahead of the entry 100 (same code); the
// rank counter as `dword` 102. Body unchanged.
// M3 lane GD r4 (19 untried fast trials + 1 diag across 2 batches with 0x196470, 0x1587f0, 0x161e60, 0x162030,
// 0x199310, 0x199460 and 0x23f3e0, all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged):
// `team_score_195ed0(short team)` with `short team = ranking.teams[rank]` hits 147 (1221 B, first form without a
// repeated loop test that reproduces retail's `xor ebp, ebp; cmp word ptr [esp + 0x82], bp; jle` entry test, full
// Arm 1/2 inline expansion with repeated Arm 2 tests, and an out-of-line Arm 3 call, though calling the private `short`
// helper rather than `0x1587f0`); same with `long team` 171 (`cmpBP=False`), with `team_is_active_195ed0(short)` too
// 173 (1193 B, `cmpBP=True`), with mixed 3rd arm `0x1587f0` 228 (`0x1587f0` still inlines); `team_is_active_195ed0(short)`
// alone 221; `short team` on main's 100 base 227 (1259 B), with plain inline mixed 3rd arm 240, with split `statborg`
// `if` 227, with `statborg` local 227, with real `0x161e60` 165 (1210 B), with `__forceinline` active + inline score
// 322 (1051 B); on `__forceinline` + `short team` + mixed 3rd arm: inline clamp helper 344 (1029 B), inline rank-loop
// helper 407 (965 B), `long rank = 0;` init 241, `MAX(0, MIN(0x7fff, ...))` 315, `while` pre-inc 240, `team_count -
// rank > 0` 319; direct `g_4e9ae8->flags` 100; native `PIN(0x1587f0)` without `entry` ptr 192. Diagnostic `#pragma
// auto_inline(off)` around `0x195ed0` on `__forceinline` + `short team` + mixed 3rd arm 240 (does not stop LTCG from
// inlining cross-TU `0x1587f0`).
// M3 lane 6 r290 (H2M_FAST with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH; control 100; body unchanged).
// Diagnostics: one more enclosing test (`if (team != NONE)`) around the rank loop's clamp 155 (1210 B: the third read
// becomes a call, to the file's out-of-line copy of the score helper, and the second read's team test is called), so
// the third read follows site frequency and ours expands one level deeper than retail; that over the real 0x1587f0 175
// (1197 B); the guard with `__forceinline` on the file's team test 312 (1061 B, all three reads called). Forms: the
// clamp with the upper bound tested first 248 (1277 B); the clamp into a named `long score` stored narrowed 100 (same
// code).
// M3 lane GC r8 (26 fast trials across 2 batches with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and
// 0x23f3e0, all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged): nested `if (g_510ca0) { if
// (!g_510cb1) ... }` and two early returns tie the `&&` outer guard (native `PIN(0x1587f0)` `long`/`short` team
// 192/135, `if/else-if/else` 182; `__forceinline` + `short team` + mixed 3rd arm `0x1587f0` 240, `if/else-if/else`
// 245); `short rank` (both loops or team loop only, split decl) 205..324 (adds `movsx` per step, `cmpBP=0`); direct
// `ranking.teams[rank]` with `short rank` 276. On the `__forceinline` + `short team` + mixed 3rd arm `0x1587f0` base
// (240): `rank != ranking.team_count` 240, `ranking.team_count > rank` 240, `long rank = 0` ahead of `for (; ...)` 241,
// `>= 0 ? (<= 0x7fff ? 0x1587f0 : 0x7fff) : 0` 255, nested preset `entry->value` `if`s 351, `continue` clamp 236,
// nested `else { if }` 245, function-scope `rank` 240 (all keep arm 3 inlined); lane 4 r302's guarded control re-measured
// 24 (`1210 B`, `cmpBP=1`, `al=8, mk=8`). With `__forceinline` active + plain inline `team_score_195ed0(short)`: mixed
// 3rd arm 215, local 320; plain inline `short team_score_195ed0(short)` with `short team` hits 86 (`1213/1210 B`,
// `341/341` insns, `cmpBP=1`, `al=37, mk=14`, repeating arm 2 tests and outlining arm 3 without a repeated loop guard,
// NOT kept: calls private `team_score_195ed0` instead of `0x1587f0` and narrows score compares to 16-bit).
// M3 lane 4 r310 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100,
// aligned 67, masked 45). On main's long-team base: the score copy testing the team through the real team query
// 180 (1225 B); the score copy spelled as 0x1587f0's own body (real team query, the statistics getter for the read)
// 192 (1241 B); the teams flag typed `bool` 100 (same code); the player loop's index a `short` 727 (795 B: the four
// passes no longer unroll); the team-active copy `__forceinline` alone 322 (1051 B, all three reads called). Reading:
// ours calls the team test (0x161e60) in the third read and expands the score, where retail expands the second
// read's team test and calls the whole 0x1587f0 in the third, so the split is the link-time inliner's (calibration),
// and the flag order still needs the results block as one object (the held forms above). Body unchanged.
// M3 lane GA r76 (11 untried clean fast trials + 1 diag with all 7 peers 0x196470/0x1587f0/0x161e60/0x162030/0x199310/
// 0x199460/0x23f3e0 MATCH throughout; control 100 at 1211/1210 B, +0xc, al=166, mk=45; body unchanged): short-returning
// non-ternary `team_score_195ed0(long)` 147 (1210 B, mk=42); `short team` + separate `if/else-if/else` stores calling
// `team_score_195ed0` 243 (1273 B) or real `function_1587f0` 182 (1227 B); nested `if` / `word mask` local inside
// `team_is_active_195ed0` 100 / 100 (same code); direct `ranking.teams[rank]` everywhere in rank loop on main / ternary
// score 216 (1257 B, mk=40) / 213 (1257 B, mk=38); ternary score without `entry` pointer 104 (1213 B); struct-assigned
// 0x90-byte config copy 100 (same code, `g_510ddb` load still ahead of copy); ternary score + shift-mask active 160;
// ternary score + real `0x161e60` 165 (1210 B). Diagnostic `#pragma inline_depth(1)` around `0x195ed0` calling real
// `function_1587f0` 192 (1241 B, cross-TU `0x1587f0` still expands at all three arms).
// M3 lane 13 r200 (H2M_FAST with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100, aligned
// 45). The player loop through 0x196470's own views (the player through its result-variable getter, the record as
// its device entry, the copy from the player's settings and the 0xff store as its NONE byte) 100; the getter alone
// 100; the copy's source alone through the player's settings 100 (the 100s the same code: the flag load still rises
// above the copy); the copy through a file-local `__forceinline` byte-copy helper (diagnostic) 747 (773 B: the
// player loop rolls and the flag load still leads the copy); the ranking and rank declared at the outer block's top
// 100. Retail's 0x196470 tests the lookup's lower bound on a pointer based at the first settings field (0x511044) and
// keeps NONE on its own counter, so its records' symbol starts above 0x510fa0, below the flag. Body unchanged.
// M3 lane GD r13 (18 fast trials across 2 batches with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and
// 0x23f3e0 all MATCH; control 100 at 1211/1210 B, +0xc, al=67, mk=45; body unchanged): calling real `function_1587f0`
// emits 12/7 calls (expanding `0x1587f0` in all three arms while leaving `/Ob1` `0x161e60` and `0x162030` out of line
// at each arm): with `short team` + `PIN` / `if-else-if` into `long score` / cast-in-arms / `0 >` / `team_count` local
// / `while` 135 (1225 B, fr=0x78), direct `ranking.teams[rank]` 136 (1229 B), `>= 0 ? <= 0x7fff` 197 (1241 B), `long
// team` + `if-else-if` into `long score` 192 (1241 B), no `entry` pointer 187 (1237 B, fr=0x74); `team_score_195ed0`
// with real `0x161e60` + `short team` 165 (1210 B, 9/7 calls); plain-inline `short`-param helpers + 3rd arm `0x1587f0`
// 201 (1241 B, 8/7 calls). On main's inline helpers: both ternary 113 (1210 B); `short`-param ternary 184 (1226 B);
// `__forceinline` active + ternary score (`long`/`short`) 322/310 (9/7 calls, all three arms called); direct
// `g_511a74[team]` in player loop 246 (with ternary score 245). Body unchanged.
// M3 lane 2 r201 (H2M_FAST with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100; no guard,
// the clamp over the file's score copy): the score copy `__forceinline` with the team test copy taking a `short` and the
// rank loop's team a `short` 221 (1257 B); both copies `__forceinline` with the `short` team 220 (1261 B); the team test
// copy `__forceinline` and the score copy taking a `short`, `short` team, 320 (1051 B, all three reads called); that with
// the team test copy taking a `short` too 310 (1061 B); the score copy `__forceinline` taking a `short` and the team
// test copy taking a `short`, `long` team, 198 (1241 B). Body unchanged.
// M3 lane 2 r203 (H2M_FAST with 0x196470, 0x1587f0, 0x161e60, 0x162030 and 0x199310, all MATCH; control 100,
// aligned 75). Diagnostic (file flags, not kept): 0x161e60's file without /Ob1 442 (1301 B), with the clamp over the
// real 0x1587f0 442 (the same code): the first loop's team test then expands where retail calls 0x161e60, so the
// rank loop's inlined team tests come from an inline copy, as here. Forms: the score copy reading
// `function_xaee93d()->statborg` directly 116 (1210 B, frame 0x78: the engine pointer stays in EBP and all three reads
// change); the player loop's team a `char` 299; that with the direct statborg read 315 (1221 B); the player-rank store
// through the device view's byte at 0xa0 100; the rank loop's entry a reference 100; the teams flag defined beside the
// other results pieces in the globals file (declared extern here) 100 (the 100s the same code). Body unchanged.
// M3 lane GB r79 (14 untried fast trials with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0
// all MATCH throughout; control 100 at 1211/1210 B, +0xc, al=88, mk=64; body unchanged): on the `__forceinline` +
// `short team` + mixed 3rd arm `0x1587f0` base (240): `ranking.teams[rank]` at arm 3 only / all 3 arms 234/230 (1269 B,
// 8/7 calls), nested `if`s inside both `__forceinline` helpers 240 (+ `if/else-if/else` clamp 245 at 1275 B), `short`
// param on both helpers / score helper only 201 (1241 B) / 228 (1259 B), `short team_count` local 240, `(short)` cast
// inside arm 3 239, `__forceinline` per-player body helper in the 4x-unrolled loop 240, pointer-walk address loop 247
// (all 10 keep cross-TU `0x1587f0` expanded at arm 3, `8/7` calls, `cmpBP=0`). On main's 100 base: `short team_count`
// local 100, nested `if`s inside plain inline helpers 100, `(short)` cast inside arm 3 101 (1212 B), pointer-walk
// address loop 155 (1224 B). Body unchanged.
// M3 lane GB r81 (17 untried fast trials across 2 batches with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460
// and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged): on main's 100 base: hybrid
// `if (< 0) entry->value = 0; else entry->value = (short)(> 0x7fff ? ...)` 135 (`short team` 217, via `long score` local
// 100), plain `inline` helpers with mixed 3rd arm `0x1587f0` 191 (`short`-param helpers + `short team` 201), `short team` +
// `team_score_195ed0(short)` with `statborg` local 147 (`1221 B, bp=1`), flipped `>= 0` / `<= 0x7fff` nested `if/else` 121
// (`short team` 269); real `function_1587f0` in all 3 arms with `short team` + nested `else { if }` 182 (`12` calls), and
// with `rank = 0; if (rank < ranking.team_count) for (...)` guard 189 (`short team`, `11` calls) / 171 (`long team`, `bp=1`,
// `11` calls: proves even cross-TU `0x1587f0` outlines Arm 3 under a 1-level site-frequency cut). On `__forceinline` + `short
// team` + mixed 3rd arm `0x1587f0` (`240`): `if (team >= 0)` inside plain `for` 176 (`al=25, mk=25, bp=1, 7 calls`: confirms
// both `cmp word ptr [esp + 0x82], bp` and out-of-line `call 0x1587f0` follow site frequency without a repeated loop test),
// `rank = 0; if (rank < count) do ... while` 240, hybrid `if`/ternary 231 (via `long score` 240), early outer return 240,
// flipped `>= 0` / `<= 0x7fff` 271. Body unchanged.
// M3 lane 11 r216 (H2M_FAST with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0, all MATCH
// each run; control 100; body unchanged). LEAD, HELD as a patch: a byte match (fast screen, fast check, and a plain
// check of this file's 29 functions with 0x1587f0, 0x161e60, 0x162030, 0x23f3e0, 0x41640, 0x24cf66, 0x185be0 and
// 0x1c4590, 37 of 37 MATCH) that changes no global definition and leaves 0x196470's body alone. Cause: retail re-reads
// the teams flag after every store into a player's record or a team's entry (the first loop and the four unrolled
// passes), which the compiler does only when the flag and those stores are one symbol. The form: lane 4 r302's forms
// in this function (both file-local copies `__forceinline`, the guard ahead of the rank loop, the `short` team, the
// clamp's tests over the score copy with its value from 0x1587f0), and every results piece this function touches (the
// final flag, the teams flag, the team entries, the player records, the counters, the addresses) addressed through the
// game build's whole results type laid over the first piece (`(*(s_game_results *)&g_510cb0)`, the type's header
// included in both builds), the object named at each use. A pointer local to that object 325 (the first loop counts
// down; a const pointer the same). Ablations on the match: without `__forceinline` 156, without the guard 216, a long
// team 123, the clamp over the copy alone 196, over 0x1587f0 alone 165, the object form without lane 4's forms 76.
// Steps on the way: the player loop's flag read at a negative offset from the devices 383 (1259 B); the record address
// through integer arithmetic 100 (same code); the player loop's flag and records from the results base 333; lane 4's
// forms with that 328 (the separate flag is promoted to BL across the first loop); with all three flag uses and the
// records from the base 328; plus the first loop's team entries from the base MATCH. HELD because the check build
// still declares the block's pieces as separate globals, so only this function would see one object (the
// coordinator's ruling of 2026-11-27 holds one-object forms until the whole block is modelled consistently), and
// because the form takes the first piece's address. Needs a ruling before it is applied.
// M3 lane GD r24 (14 untried source trials + 1 `#pragma inline_depth(0)` diag across fast checks with 0x196470,
// 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B,
// +0xc; body unchanged): both helpers ternary 113 (1210 B); ternary score with `short team` 216 (1257 B), with mixed
// 3rd arm `0x1587f0` long/short team 191 (1237 B, 8/7 calls) / 240 (1273 B, 8/7 calls), with `if/else-if/else` + 3rd
// arm `0x1587f0` 192 (1237 B, 8/7 calls), with `(short)` arm casts 95 (1211 B, under keep bar), with `entry` declared
// ahead of `team` 95 (1211 B, under keep bar); `(short)rank < ranking.team_count` loop test on main / ternary score
// 149 / 144 (1210 B, `cmp word ptr [esp + 0x82], bp` without a repeated loop guard) and on `__forceinline` + `short
// team` + mixed 3rd arm 226 (1269 B, 8/7 calls); no `entry` pointer on main 105 (1213 B) and on `__forceinline` +
// `short team` + mixed 3rd arm 243 (1273 B, 8/7 calls); `statborg` local inside main's `team_score_195ed0(long)` 100
// (same code); `__forceinline` + `long team` + mixed 3rd arm 191 (1237 B, 8/7 calls). Diagnostic `#pragma
// inline_depth(0)` around `0x195ed0` on `__forceinline` + `short team` + mixed 3rd arm 957 (565 B, 13/7 calls).
// Body unchanged.
// M3 lane GA r88 (20 compiled untried fast trials across 2 batches with 0x196470, 0x1587f0, 0x161e60, 0x162030,
// 0x199310, 0x199460 and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc, al=67, mk=45; body
// unchanged): on main's plain `inline` helpers: flat inlined active check inside ternary `team_score_195ed0` 190
// (1173 B, `al=52, mk=38`); ternary `team_score_195ed0` with `if/else-if/else` stores 179 (1229 B), two early outer
// returns 95 (1211 B, `al=59, mk=45`, under keep bar), nested active `if` 95 (same code), reversed rank/score store
// order 108, `while` rank loop 163 (1213 B, 6/7 calls), `(flags & 0x20) != 0` 172 (1210 B; same on main 172);
// ternary `long`/`short` `team_score_195ed0(short)` with `short team` across all 3 arms 192 (1241 B, `al=52, mk=38`,
// repeats arm 2 range/mask test verbatim while arm 3 still calls `0x161e60`) / 196 (1244 B); plain 3-step early-return
// helpers 184 (1237 B); direct `s_score_display` struct without cast 100 (same code); plain `inline short
// team_score_195ed0(short)` + `short team` + mixed 3rd arm `0x1587f0` 223 (1257 B, 8/7 calls). On `__forceinline` +
// `short team` + mixed 3rd arm `0x1587f0`: `short`-return `short`-param helpers 180 (1225 B, 8/7 calls), flat active
// check 196 (1241 B, 8/7 calls), both ternary 243 (1274 B, 8/7 calls), early-return score 240 (1273 B, 8/7 calls),
// ternary score + `if/else-if/else` 252 (1285 B), inverted `>= 0`/`<= 0x7fff` direct stores / local 271 / 257 (all
// keep cross-TU `0x1587f0` expanded at arm 3 without an enclosing loop guard). Body unchanged.
// M3 lane 4 r316 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0, all
// MATCH; control 100 at 1211/1210 B, +0xc, 55 differing aligned rows): both rank loops with their own scoped counters
// 100 (same code); the first loop's team entry through a named entry pointer 100 (same code); the player loop's team
// index as `char` 299 (1211 B, 67 rows); the player record's address formed at the loop top ahead of the player test
// 100 (same code); the second rank loop's record through a named pointer 100 (same code). The teams flag is still read
// ahead of the configuration copy (the held one-object form above is the only one that moves it). Body unchanged.
// M3 lane GA r91 (15 untried fast trials + 1 `#pragma inline_depth(1)` diag with 0x196470, 0x1587f0, 0x161e60,
// 0x162030, 0x199310, 0x199460 and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged):
// on `__forceinline` + `short team` + mixed 3rd arm `0x1587f0`: inline outer predicate `results_can_update_195ed0`,
// inline bit-5 predicate `engine_flag5_195ed0`, both predicates together, `++rank`, per-arm `(short)` casts,
// reversed bound compares `0 > v`/`0x7fff < v`, `__forceinline` clamp/rank-loop/rank-block depth wrappers, and diag
// `#pragma inline_depth(1)` all 240 (1269 B, 8/7 calls, `bp=0`); `short`-return `long`-param score helper 220 (1257 B,
// 8/7 calls); plain-inline `short`-param score helper + both predicates + mixed 3rd arm 228 (1259 B, 8/7 calls). On
// main: both predicates together 163 (1213 B, 6/7 calls: inlines arm-3 team test and hoists `g_4e9ae8`), with `short
// team` 220 (1261 B, 6/7 calls); real `0x1587f0` in all 3 arms with both predicates or `__forceinline` clamp wrapper
// 135 each (1225 B, 12/7 calls). Cross-TU `0x1587f0` stays expanded at arm 3 without an extra enclosing branch, and
// `g_510ddb` stays hoisted ahead of `memcpy` under the split globals. Body unchanged.
// M3 lane 7 r284 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0, all MATCH
// each run; control 100 at 1211 B): the team rank loop bounded by a `team_count` local read after the ranking call 100;
// the player rank loop bounded by a `player_count` local 100; `rank` declared ahead of the ranking record 100; the
// address loop's observer and connected flag declared where they are set 100 (the four the same code); the record's
// address index stored ahead of the configuration copy 150 (1210 B; the teams flag is still read ahead of the copy).
// Body unchanged.
// M3 lane GA r95 (15 compiled untried fast trials across 2 batches with 0x196470, 0x1587f0, 0x161e60, 0x162030,
// 0x199310, 0x199460 and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged): on main's
// 100 base: per-arm `(short)` casts, `player_index` local in player-rank loop, `local_mac` local in address loop, and
// `s_input_entry &entry` in player loop 100 each (same code); dropping duplicate `function_x340af0()` in
// `team_score_195ed0` 116 (`1210 B, 6/7 calls`); `short`-return `team_score_195ed0(long)` with `s_statborg *` local
// 147 (`1210 B`); `(unsigned long)team < 8` in `team_is_active_195ed0` 180 (`1193 B`); computing both `team_rank` and
// `team_value` before `entry` 180 (`1225 B`); `unsigned long` team/address loop counters 208 (`1240 B`); unconditional
// active/flag stores in first team loop 324 (`1211 B`). On `__forceinline` + `short team` + mixed 3rd arm `0x1587f0`:
// dropping duplicate `function_x340af0()` 211 (`1257 B, 8/7 calls`); `if (team != NONE)` around rank-loop body 184
// (`1226 B, 7/7 calls, bp=0`, outlines Arm 3 `call 0x1587f0`); `if (team >= 0 && team < 8)` around score store 216
// (`1257 B, 7/7 calls, bp=0`, outlines Arm 3); `unsigned long` rank counter 240 (`1269 B, 8/7 calls`); `if
// (ranking.team_count > 0 || ranking.player_count > 0)` around both rank loops 278 (`1301 B, 8/7 calls`). Body unchanged.
// M3 lane GB r95 (14 compiled untried fast trials with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and
// 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged): on main's 100 base: external-linkage
// `inline` helpers, `(long)ranking.team_count`, and `TEST_FIELD_BIT` bit-5 check all 100 (same code); on ternary
// `team_score_195ed0` (95): external-linkage `inline` helpers, nested active `if`, and `(dword)` mask with `1u << team`
// all 95 (1211 B, under keep bar), `sb`+`running` locals 217 (1257 B). On `__forceinline` + `short team` + mixed 3rd arm
// `0x1587f0` (240): external-linkage `inline` helpers, `short value` clamp local, `(long)ranking.team_count`, and
// `datum_get_absolute_inlined` in player loop all 240 (1269 B, 8/7 calls, bp=0), `flags & 0x20` 236 (1269 B, 8/7 calls),
// storing `entry->value` before `entry->unknown01` 239 (1269 B, 8/7 calls), `sb`+`running` locals 285 (1305 B, 8/7
// calls). Body unchanged at 100.
// M3 lane GA r98 (13 compiled untried source trials + 1 frequency diagnostic with 0x196470, 0x1587f0, 0x161e60,
// 0x162030, 0x199310, 0x199460 and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged):
// on main 100 base: Loop 1 `entry` pointer, Loop 4 `player_idx` local, and `bool has_scores` all tie 100 (same code);
// `entry->value` stored before `entry->unknown01` 109; Loop 5 direct `address->data[7]` stores 144 (`1198 B`);
// `short`-return ternary `team_score_195ed0(long)` 160 (`1210 B`); ternary `team_score_195ed0` without duplicate
// `function_x340af0()` 164 (`1210 B, 6/7 calls`); `short clamped` before rank store 167; `0 < ranking.team_count -
// rank` 207; Loop 2 direct `record->configuration.team_index` (no `team` local) 301. On `__forceinline` + `short
// team` + mixed 3rd arm `0x1587f0` (240): `rank <= ranking.team_count - 1` 240, `has_scores` local 240, `while` with
// `rank = 0` ahead of `0x23f3e0` 241 (all 8/7 calls, `bp=0`). Diagnostic (reverted): an extra outer branch ahead of
// `0x23f3e0` drops Arm 3's frequency enough to outline `call 0x1587f0` and emit `xor ebp, ebp; cmp word ptr
// [esp+0x82], bp; jle` verbatim (`7/7 calls, bp=1`, all 80 team-rank-loop insns exact) without any loop guard. Body
// unchanged at 100.
// M3 lane GC r36 (12 compiled untried fast trials with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and
// 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged): adding all other retail callers of
// `0x1587f0` (`0x64d70`, `0x159460`, `0x162060`, `0x19e1c0`) to the fast image leaves cross-TU `0x1587f0` expanded at
// Arm 3 (`__forceinline`/plain + `short team` + mixed 3rd arm 240/240 at 1269 B, 8/7 calls; native 3-arm `0x1587f0`
// 135 at 1225 B, 12/7 calls). Expanding Arms 1 and 2 via a ternary macro (`TEAM_SCORE_195ED0`) still expands `0x1587f0`
// at Arm 3 (`short team` 234 at 1269 B, `long team` 191 at 1237 B, macro both score+active `short team` 178 at 1225 B,
// all 8/7 calls, `bp=0`), whereas calling plain `static inline team_score_195ed0` at Arm 3 outlines Arm 3 without a
// loop guard (`short team` 95 at 1210/1210 B, 7/7 calls, `bp=0`, under keep bar and private callee; `long team` 176 at
// 1193 B, 7/7 calls). On `__forceinline` + `short team` + mixed 3rd arm `0x1587f0`: swapped inner `if (< 0) ... else if
// (<= 0x7fff)` via local/direct 240/245, bitfield-5 `TEST_FIELD_BIT` 240, and plain `static` flag-5 helper 234 (9/7
// calls), all `bp=0`. Body unchanged at 100.
// M3 lane 12 r243 (H2M_FAST with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0, all MATCH;
// control 100 at 1211/1210 B, aligned 45, masked 25): the score copy testing the existing 0x161e60 instead of the
// file's team test copy 180 (1225 B); the statistics block named once in the score copy 100 (same code); `short rank`
// 222 (1255 B); the rank loop ending on `!=` 100 (aligned 47); the first team loop's entry through a named pointer as
// in the player loop 100 (same code); the player loop's team read ahead of one joined `g_510ddb && team != NONE` test
// 281; the ranking flag as an 0x20 mask test 172 (1210 B, aligned 51). The four flag reads hoisted above the configuration copy
// follow from the check build declaring the results' pieces as separate globals (retail stores through the records
// into the same object, so the flag cannot move); the matching form models the block as one object and is held for
// that decision. Body unchanged.
// M3 lane 3 r368 (H2M_FAST with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0, all MATCH;
// control 100 at 1211/1210 B, +0xc). The team-rank loop's guard is where the two still part after the copies: retail
// zeroes EBP and compares the count's word in memory against it, ours sign-extends the count and tests it. Forms: the
// guard written `ranking.team_count > rank` 100 (same code); `short team` 227 (1259 B, first +0x7); the ranking flag
// test without the `(bool)` 172 (1210 B); the score read into a local ahead of the entry pointer 225 (1148 B); the
// player-rank loop through a named record pointer 100 (same code). Body unchanged.
// M3 lane 7 r287 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0, all
// MATCH each run; control 100). Forms: both rank loops with `++rank` 100; the player-rank store through a named
// record pointer 100; `rank` declared in each loop header 100 (the same code each); the score clamp stored without
// the `(short)` cast 100 (same code); the rank loop reading the ranked team at each use instead of a local 216
// (1257 B, first +0x7). Body unchanged.
// M3 lane GB r108 (15 compiled untried fast trials + 1 repro with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310,
// 0x199460 and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc, al=67, mk=46; body unchanged): on
// HEAD `100` base: inner `<= 0x7fff` ternary (`< 0 ? 0 : (<= 0x7fff ? score : 0x7fff)`) 100 (`1211 B, al=62, mk=44`),
// `if/else if (<= 0x7fff)/else` 128 (`1221 B, mk=44`). On `__forceinline` + `short team` + mixed 3rd arm `0x1587f0`
// (repro 240 at `1269 B, 8/7 calls, bp=0`): inner `<= 0x7fff` ternary 240 (`al=83`), `if/else if (<= 0x7fff)/else`
// 245 (`1275 B`), `s_statborg *statborg` local inside `team_score_195ed0` 240, Loop 1/4 named pointers 240, explicit
// `game_engine_get() && TEST_FIELD_BIT(flags184.bit0)` in `team_is_active_195ed0` 194 (`1237 B, mk=40`), nested-`if`
// helper bodies (alone, + Loop 1/4 locals, + `<= 0x7fff`, + nested Loop 5 `observer`/`channel` `if`s, + nested outer
// `g_510ca0`/`!g_510cb1` `if`s) all 240 (`long team` 191 at `1237 B`), ternary-return Arms 1/2 + `0x1587f0` Arm 3 243
// (`1274 B`), all-nested structure with native 3-arm `0x1587f0` 192 (`1241 B, 12/7 calls`); all keep `0x1587f0`
// expanded (`bp=0`). Body unchanged at 100.
// M3 lane GB r110 (14 compiled untried source trials + 1 `#pragma inline_depth(2)` diag with 0x196470, 0x1587f0,
// 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc,
// al=67, mk=46; body unchanged): on HEAD `100` base: nested outer `if (g_510ca0) { if (!g_510cb1) ... }`,
// `PIN(..., (short)0, (short)0x7fff)`, Loop 5 nested `if (observer)` / `if (channel != NONE)`, Loop 5 `byte
// connected` with `1`/`0`, and Loop 3 `(char)(ranking.team_ranks[rank] / 2)` with `s_input_entry *const` all tie
// 100 (same code); Loop 2 `short team` 331 (`1243 B`), Loop 2 `unsigned long index` 254 (`1211 B, +0x7`), `MIN(MAX(
// team_score_195ed0(team), 0), 0x7fff)` 327 (`1337 B`), `bool running = function_x340af0()` local in
// `team_score_195ed0` 199 (`1241 B`), Loop 4 `short` rank alone 175 (`1223 B`). On `__forceinline` + `short team` +
// mixed 3rd arm `0x1587f0` (`240`, `8/7` calls, `bp=0`): Loop 5 init-at-decl + nested `if`s, `(short)` clamp bounds,
// and diagnostic `#pragma inline_depth(2)` all tie 240 (`1269 B, 8/7 calls, bp=0`); `bool running` local 263
// (`1285 B, 8/7 calls`), Loop 4 `short` rank alone 243 (`1271 B, 8/7 calls`). Body unchanged at 100.
// M3 lane GA r115 (HELD, plain confirmed 100 -> 24 at exact 1210/1210 B, +0xa5, 341/341 insns, 7/7 calls,
// `cmp word ptr [esp + 0x82], bp`; all 28 matched peers in this file, 0x1587f0, 0x161e60, 0x162030, 0x23f3e0, and
// flippers 0x1c4590/0x24cf66/0x214ac0/0x214b80 MATCH; 24 fast trials across 2 batches): changing Loop 1 from
// `for (long team = 0; team < 16; team++)` to `long team = 0; while (team < 16) { ... team++; }` (identical Loop 1
// code, no repeated loop guard) lowers Loop 3's LTCG inline weight so that with `__forceinline` on the existing
// `team_is_active_195ed0`/`team_score_195ed0`, `short team = ranking.teams[rank]`, and `function_1587f0(team)` on the
// third clamp arm, MSVC outlines Arm 3 to retail's `call 0x1587f0` and emits retail's `xor ebp, ebp; cmp word ptr
// [esp+0x82], bp; jle` verbatim, leaving only the 24 hoisted `g_510ddb` rows in the four unrolled Loop 2 passes.
// Ablations (fast): Loop 1 `while` alone with `__forceinline`+`short team`+mixed 3rd arm 24 (kept; also 24 with
// `while` Loops 4 & 5); Loop 1 `long team; for (...)` 240; Loop 4 `while` alone 240; plain `inline` + `short team`
// + Loop 1 `while` mixed/PIN 320/322 (`9/7` calls); `__forceinline` + `short team` + 3-arm `PIN` + Loop 1 `while`
// 220 (`6/7` calls); native 3-arm `PIN(function_1587f0)` + `short team` + Loop 1 `while` 228 (`10` calls); `long
// team` + `__forceinline` + mixed + Loop 1 `while` 147 (`bp=1, 7/7` calls). Other untried trials: on HEAD, Loop 1
// `while` 322 (`1051 B, 9` calls), Loop 4 / Loop 5 `while` 100/100, Loop 1 nested `g_510ddb` 333, Loop 5 swapped
// `memcmp` 124 / swapped local stores 102, dropping `function_x340af0()` in `team_is_active_195ed0` 322, plain clamp
// helper `long`/`short` 191/240; on `__forceinline` + `short team` + mixed 3rd arm (`240`): dropping `function_x340af0`
// in active 211, direct `function_xaee93d()->statborg` 265, shift-right mask 216, early-return active 240, outer
// `ranking` 240, Loop 1 nested `g_510ddb` 433.
// HELD by machine 3: the loop rewritten as a `while` to move the inline weight, `__forceinline` on the
// existing helpers and the third clamp arm calling 0x1587f0 directly are kept only inside a byte match; patch kept.
// M3 lane GB r113 (16 compiled untried fast trials with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and
// 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc, al=67, mk=46; body unchanged): on clean HEAD `100`
// base: Loop 1 `entry` + `== false`, Loop 3 reversed bound compares `0 > v`/`0x7fff < v`, Loop 5 2-use `owner` local,
// Loop 5 `byte *data` local, and shared C89 `team`/`index` loop decls all tie `100` (same code); Loop 2 `short team`
// `331` (`1243 B`), Loop 2 `team` scoped inside `!= NONE` `301` (`1211 B`), `team_score_195ed0` early return with
// `statborg` local `163` (`1210 B`), `team_is_active_195ed0` direct single-return `&&` expression `151` (`1210 B`). On
// `__forceinline` + `short team` + mixed 3rd arm `0x1587f0` (`240`): Loop 2 `while` (`t15`) also hits `24` (`1210/1210 B,
// +0xa5, 341/341 insns, 7/7 calls, bp=1, al=16, mk=16`, same held class as GA r115's Loop 1 `while`), whereas Loop 5
// `while` (`t16`) stays `240` (`8/7 calls, bp=0`), confirming the inline-weight trigger is accumulated strictly ahead of
// Loop 3; non-`while` Loop 1 `entry`, Loop 5 `owner`, and Loop 2/5 C89 `index` all tie `240` (`Loop 2 short team` `411`).
// Body unchanged at 100.
// M3 lane GC r51 (28 compiled untried fast trials across 2 batches with 0x196470, 0x1587f0, 0x161e60, 0x162030,
// 0x199310, 0x199460 and 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc; body unchanged): on clean
// HEAD `100` base: Loop 1 `++team`, Loop 2 `++index`, Loop 1/2 `continue` guards, and direct `g_4e9ae8` bit-5 read all
// tie `100` (same code); Loop 1 `team != 16` `101`; Loop 2 `index != 16` `748` (`773 B`, stops 4x unrolling); Loop 1
// `do-while` `322` (`1051 B, 9/7 calls`, same inline-weight drop as Loop 1 `while`); file-local Loop 1 inline helper
// `535` (`1003 B, 9/7 calls`, outlines). On `__forceinline` + `short team` + mixed 3rd arm `0x1587f0` (`240`, `8/7
// calls, bp=0`): Loop 1 `do-while` (braced or unbraced) and Loop 1 `for (long team = 0; team < 16; ) { ... team++; }`
// all hit `24` (`1210/1210 B, +0xa5, 341/341 insns, 7/7 calls, bp=1, al=16, mk=16`, match-only class; dropping
// `__forceinline` on `team_is_active_195ed0` or `team_score_195ed0` alone gives `190` at `9/7 calls, bp=1` or `312` at
// `9/7 calls, bp=0`), Loop 2 `do-while` (`757`, rolls Loop 2) and a file-local Loop 1 inline helper (`376`, outlines
// Loop 1) also trigger `7/7 calls, bp=1`, proving the inline-weight drop is specifically removing a `for`-header
// increment clause (or the loop itself) ahead of Loop 3; keeping the `for`-header increment (`++team`/`++index`, `!=
// 16` `241`/`696`/`697`, `continue` guards, `long team = 0; for (; ...)`, braced `for`, direct `g_4e9ae8`, Loop 2
// counter ptr, file-local Loop 2 body inline helper `858`) stays `bp=0` (`240..858`). Body unchanged at 100.
// M3 lane 3 r370 (fast screen with 0x196470, 0x1587f0, 0x161e60 and 0x162030, all MATCH each run; control 100): the
// address-index store ahead of the configuration copy 150 (1210 B; the teams flag is still read ahead of the copy);
// the rank loop's score stored ahead of its rank byte 109; the player loop's team entry written through the table
// under one joined test 246 (1243 B); the player declared in its test 100 (same code); the score helper's team test
// through the real 0x161e60 180 (1225 B). Body unchanged.
// M3 lane GA r122 (16 compiled untried fast trials with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and
// 0x23f3e0 all MATCH throughout; control 100 at 1211/1210 B, +0xc, 341/341 insns, 7/7 calls, al=67, mk=45; body
// unchanged): on HEAD `100` base: Loop 2 direct `g_4e8c24` pool check (no `machine_player_try_get`), Loop 2 direct
// `g_511000.entries` (no `input_device`), Loop 2 typed struct assignment in place of `memcpy`, Loop 1 `dword team`,
// Loop 1 `team <= 15`, and 2-level split `if` in `team_score_195ed0` all tie `100` (same code); Loop 1 & Loop 2
// `<= 15` `102` (`1211 B, al=69, mk=47`). On `__forceinline` + `short team` + mixed 3rd arm `0x1587f0` (`240`, `8/7`
// calls, `bp=0`): Loop 2 direct pool check, Loop 2 direct `g_511000.entries`, Loop 2 struct assignment, Loop 1
// `dword team`, loop-scoped `rank` in Loops 3 & 4, Loop 1 `team <= 15`, `g_511bf4.all[index * 0x1b5]`, and removing
// all inline helper calls in Loops 2 & 4 together all tie `240` (`1269 B, 8/7 calls, bp=0`); Loop 1 & Loop 2 `<= 15`
// `242` (`1269 B, 8/7 calls, bp=0`), confirming none of these non-`while` Loop 1/2/4 rewrites shifts Loop 3's LTCG
// inline weight. Body unchanged at 100.
// M3 lane 16 r253 (fast checks; control 100 at 1211/1210 B): the whole results block modelled as one object for
// the check build (every piece name from 0x510cb0 to the address entries a field of one 0xdcd8-byte object, no
// piece left as its own global; a diagnostic model, not kept). Over the 225 functions of the block's seven user
// files: this function 76 with its body unchanged, and two matched functions move: 0x196470 158 (751/776 B) and
// 0x1994a0 1 (its loop-end pointer past the address entries is unverified while the object is not named for
// 0x510cb0). With lane 4 r302's forms on top this function reaches 1 (1210 B, the same end-pointer field only), so
// the model plus those forms is the match the held one-object leads describe. The blocker is 0x196470: in its
// device loop the record-index NONE test becomes a pointer compare against the record base less one record
// (inside the object), where retail and main keep a separate offset counter for it; reaching its records
// through input_device(index) instead of the first record's pointer keeps 158. The block with the device records
// left as their own global keeps 0x196470 matched but puts this function at 315 (1197 B), 316 with lane 4's
// forms: the teams flag is then read ahead of the record stores again. So the two functions want conflicting
// models (this one the records and the flag in one object, 0x196470 the records' base within one record of
// their own start); one of them still has another source form for its record access. Body unchanged.
// M3 lane 6 r306 (fast screen with 0x196470, 0x1587f0, 0x161e60, 0x162030, 0x199310, 0x199460 and 0x23f3e0, all
// MATCH unless noted; control 100 at 1211/1210 B, aligned 45). LEAD, HELD as a patch: the whole results block as one
// object of the game build's results-block type (the check build's piece names defined as that object's bytes at
// their offsets, one 0xdcd8-byte definition, nothing else changed) gives 76 with the body unchanged and matches
// 0x1994a0 (the byte-array model of r253 left its end pointer at 1); with lane 4 r302's forms on top this function
// MATCHES (0x1994a0 MATCH), and the only loss in the image is 0x196470 (158, its NONE test folded into a pointer
// compare, see its note); with 0x196470's second player loop as a plain `for` 666. Diagnostics: the teams flag's
// address taken by a data initializer 100 (same code: the flag load still rises above the copy, so it is not escape
// but the separate symbols); the flag declared volatile 732 (789 B: the player loop stops unrolling). Body unchanged.
// @retail 0x195ed0
void function_195ed0(void)
{
	if (g_510ca0 && !g_510cb1)
	{
		if (!g_511020.flag)
		{
			function_199460();
		}
		for (long team = 0; team < 16; team++)
		{
			if (game_engine_team_is_active(team))
			{
				if (!g_511a74[team].active)
				{
					g_511a74[team].active = true;
				}
				if (!g_510ddb)
				{
					g_510ddb = true;
				}
			}
		}
		for (long index = 0; index < 16; index++)
		{
			s_machine_player *player = machine_player_try_get(index);

			if (player)
			{
				s_results_player_195ed0 *record = (s_results_player_195ed0 *)input_device(index);

				memcpy(&record->configuration, (byte *)player + 0x44, sizeof(record->configuration));
				record->address_index = 0xff;
				if (g_510ddb)
				{
					long team = record->configuration.team_index;

					if (team != NONE)
					{
						s_input_entry *entry = &g_511a74[team];

						if (!entry->active)
						{
							entry->active = true;
							entry->value = 0;
							entry->unknown01 = 0xff;
						}
					}
				}
				g_511bf4.groups[index][0].value = 1;
			}
		}
		if ((bool)((function_xaee93d()->flags >> 5) & 1))
		{
			s_results_ranking_195ed0 ranking;
			long rank;

			function_23f3e0((s_score_display *)&ranking, 1, false);
			for (rank = 0; rank < ranking.team_count; rank++)
			{
				long team = ranking.teams[rank];
				s_input_entry *entry = &g_511a74[team];

				entry->unknown01 = ranking.team_ranks[rank] / 2;
				entry->value = (short)PIN(team_score_195ed0(team), 0, 0x7fff);
			}
			for (rank = 0; rank < ranking.player_count; rank++)
			{
				((s_results_player_195ed0 *)input_device(ranking.players[rank] & 0xffff))->rank = ranking.player_ranks[rank] / 2;
			}
		}
		function_199310(&g_510cb0);
		for (long index = 0; index < 16; index++)
		{
			s_input_address *address = &g_51e8d4[index];

			if (address->data[6])
			{
				if (!memcmp(g_4cf7cc, address->data, 6))
				{
					address->data[8] = true;
					address->data[7] = true;
				}
				else
				{
					s_network_observer *observer;
					bool connected;

					address->data[8] = false;
					observer = *(s_network_observer **)((byte *)g_4cf780 + 8);
					connected = false;
					if (observer && simulation_watcher_find_machine((s_simulation_world_owner *)g_4cf780,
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
void function_196390(void)
{
	*(volatile bool *)&g_510cb1 = true;
	if (2 == g_4e6948->state)
	{
		long index;
		index = function_199290(&g_510cb0);
		bool local = false;

		if (index != NONE)
		{
			local = function_199250((s_address_table *)&g_510cb0, g_4cf7cc) == index;
		}
		if (function_73b10(g_510de0, g_510de4) == 2)
		{
			function_73ca0(&g_510cb0);
		}
		else if (g_510518)
		{
			g_51051c = true;
			g_51051d = false;
		}
		if (local)
		{
			if (!g_510cb2)
			{
				function_b3e90(&g_510cb0);
			}
		}
	}
	function_232d77();
}

// @retail 0x195e90
void function_195e90(void)
{
	if (g_55e4d0[g_4e9ae8->engine_index])
	{
		if (g_510ca0)
		{
			g_510ca0 = false;
		}
		if (!g_510cb1)
		{
			g_510cb2 = true;
			function_196390();
		}
	}
}

/* plays the record of one tick back into the input globals */
// @retail 0x1973f0
void function_1973f0(s_input_record *record)
{
	if (!g_510cb1)
	{
		g_511020.flag = record->flag1;
		g_511020.value = record->value4;
		g_511028.flag = record->flag8;
		g_511028.value = record->valuec;
		memcpy(input_device(0), record->devices, sizeof(record->devices));
		memcpy(&g_511bf4, record->groups, sizeof(g_511bf4));
		memcpy(g_511a74, record->entries, sizeof(record->entries));
		memcpy(g_51e8d4, record->addresses, sizeof(record->addresses));
		if (record->flag0)
		{
			function_196390();
		}
	}
}

// @retail 0x199460
void function_199460(void)
{
	long index = function_199290(&g_510cb0);

	g_511020.flag = true;
	g_511020.value = time(NULL);
	if (index != NONE)
	{
		g_51e8d4[index].data[9] = true;
	}
}

// @retail 0x1994a0
void function_1994a0(long index)
{
	long i;

	for (i = 0; i < 16; i++)
	{
		if (g_51e8d4[i].data[6])
		{
			g_51e8d4[i].data[8] = i == index;
		}
	}
}

/* retail calls function_1994a0 here; LTCG inlines it in this build */
// @retail 0x196430
void function_196430(void)
{
	long index = function_199290(&g_510cb0);

	g_511028.flag = true;
	g_511028.value = time(NULL);
	if (index == NONE)
	{
		index = function_199250((s_address_table *)&g_510cb0, g_4cf7cc);
		function_1994a0(index);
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
	char unknown01;
	byte identifier[12];
	byte unknown0e[2];
	byte settings[0x90];
	char unknowna0;
	byte unknowna1[3];
};

/* the two counters of a pair of players */
struct s_counter_pair
{
	s_input_counter counters[2];
};

/* the samples' two player indices (unknown_196d20.cpp) */
struct s_196d20_sample
{
	dword data[9];
};

struct s_record_sample
{
	byte unknown00;
	char players[2];
	byte unknown03[0x24 - 3];
};

#if GAME_BUILD
extern s_196d20_sample (&g_515c34)[1000];
#else
extern s_196d20_sample g_515c34[];
#endif

static inline s_record_player *record_player_try_get(long index)
{
	s_record_player *result = 0;

	if (index != NONE && index >= 0 && index < g_4e8c24->high_water_index)
	{
		s_record_player *player = (s_record_player *)(g_4e8c24->data + g_4e8c24->size * index);

		if (player->salt != 0)
			result = player;
	}
	return result;
}

static inline bool record_identifier_equal(void const *a, void const *b)
{
	return memcmp(a, b, 12) == 0;
}

// 0x196470 and the one results object (2026-12-05): with g_510cb0..g_51e8d4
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
void function_196470(void)
{
	if (g_510ca0 && !g_510cb1)
	{
		long player_slots[16];
		long slot_players[16];
		s_counter_pair pairs[16][16];
		s_record_device devices[16];
		s_input_counter groups[16][0x1b5];
		s_record_device *current_devices = (s_record_device *)input_device(0);
		s_counter_pair (*current_pairs)[16] = (s_counter_pair (*)[16])g_511bf4.pairs;
		s_record_sample *sample = (s_record_sample *)g_515c34;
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
					if (input_device(slot)->active && record_identifier_equal(player->identifier, input_device(slot)->unknown02))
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
					device->unknowna0 = NONE;
					device->unknown01 = NONE;
				}
				else
				{
					*device = devices[player_slots[player_index]];
				}
			}
			player_index++;
		}
		while (player_index < 16);

		memcpy(groups, g_511bf4.groups, sizeof(groups));
		for (player_index = 0; player_index < 16; player_index++)
		{
			s_input_counter *group = g_511bf4.groups[player_index];

			if (player_slots[player_index] == NONE)
				memset(group, 0, sizeof(g_511bf4.groups[player_index]));
			else
				memcpy(group, groups[player_slots[player_index]], sizeof(g_511bf4.groups[player_index]));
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
		function_199310(&g_510cb0);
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

point3f *function_b9dd0(long object_index, point3f *result);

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
bool function_1994d0(long player_index, point3f *position)
{
	bool result = false;
	s_results_player *player = (s_results_player *)(g_4e8c24->data + (player_index & 0xffff) * sizeof(s_results_player));
	long unit_index = results_player_unit(player);
	point3f *const *position_reference = &position;

	if (unit_index != NONE)
	{
		function_b9dd0(unit_index, *position_reference);
		result = true;
	}

	return result;
}
bool game_engine_team_is_active(long team);

/* marks every active team as in the game */
// @retail 0x196780
void function_196780(void)
{
	if (g_510ca0 && !g_510cb1)
	{
		long team;

		for (team = 0; team < 16; team++)
		{
			if (game_engine_team_is_active(team) && !g_511a74[team].active)
			{
				g_511a74[team].active = true;
			}
		}
	}
}

// The no-argument retail entry needs a single shared results object.
// The current split globals do not hold its sixteen player records.
// This core body remains disabled until that storage has one valid binding.
#if 0
#include "unknown_157450.h"

struct s_results_record_195ed0
{
	byte active;
	byte address_index;
	byte unknown02[0xe];
	byte appearance[0x90];
	char rank;
	byte unknowna1[3];
};

struct s_results_update_storage
{
	byte unknown000[0x12b];
	byte teams;
	byte unknown12c[0x370 - 0x12c];
	s_flagged_value started;
	s_flagged_value finished;
	byte unknown380[4];
	s_results_record_195ed0 players[16];
	s_input_entry entries[16];
	s_input_counters counters;
	byte unknown4f84[0xdc24 - 0x4f84];
	s_input_address addresses[16];
};

struct s_results_ranking_195ed0
{
	long players[16];
	short teams[8];
	char player_ranks[16];
	char team_ranks[8];
	short player_count;
	short team_count;
};

void function_23f3e0(s_results_ranking_195ed0 *ranking, long mode, bool fallback);
long function_1587f0(long team);
void function_199460();
struct s_network_observer;
struct s_machine_address;
struct s_session_machine_address;
struct s_simulation_world_owner;
long simulation_watcher_find_machine(s_simulation_world_owner const *watcher, s_machine_address const *address);
long network_observer_find_channel_by_machine(s_network_observer *observer, long owner, s_session_machine_address const *address);

// Disabled: the contiguous results object still has split shared bindings.
// Retail 0x195ed0; the storage parameter is only an analysis binding.
void refresh_results_195ed0(s_results_update_storage *results)
{
	if (g_510ca0 && !g_510cb1)
	{
		if (!g_511020.flag)
			function_199460();
		for (long team = 0; team < 16; ++team)
		{
			if (game_engine_team_is_active(team))
			{
				if (!results->entries[team].active)
					results->entries[team].active = true;
				if (!results->teams)
					results->teams = true;
			}
		}
		for (long index = 0; index < 16; ++index)
		{
			s_machine_player *player = machine_player_try_get(index);
			if (player)
			{
				s_results_record_195ed0 *record = &results->players[index];
				memcpy(record->appearance, (byte *)player + 0x44, sizeof(record->appearance));
				record->address_index = 0xff;
				long team = (signed char)record->appearance[0x7c];
				if (results->teams && team != NONE && !results->entries[team].active)
				{
					results->entries[team].active = true;
					results->entries[team].value = 0;
					results->entries[team].unknown01 = 0xff;
				}
				word *flags = (word *)results->counters.groups[index];
				*flags = (*flags & 0x8001) | 1;
			}
		}
		if ((bool)((function_xaee93d()->flags >> 5) & 1))
		{
			s_results_ranking_195ed0 ranking;
			function_23f3e0(&ranking, 1, false);
			for (long rank = 0; rank < ranking.team_count; ++rank)
			{
				long team = ranking.teams[rank];
				s_input_entry *entry = &results->entries[team];
				entry->unknown01 = ranking.team_ranks[rank] / 2;
				entry->value = (short)(function_1587f0(team) < 0 ? 0 :
					function_1587f0(team) > 0x7fff ? 0x7fff : function_1587f0(team));
			}
			for (long rank = 0; rank < ranking.player_count; ++rank)
			{
				long player = ranking.players[rank] & 0xffff;
				results->players[player].rank = ranking.player_ranks[rank] / 2;
			}
		}
		function_199310((byte *)results);
		for (long index = 0; index < 16; ++index)
		{
			s_input_address *address = &results->addresses[index];
			if (address->data[6])
			{
				if (!memcmp(address->data, g_4cf7cc, 6))
				{
					address->data[8] = true;
					address->data[7] = true;
				}
				else
				{
					address->data[8] = false;
					s_network_observer *observer = *(s_network_observer **)((byte *)g_4cf780 + 8);
					bool connected = false;
					if (observer && simulation_watcher_find_machine((s_simulation_world_owner *)g_4cf780,
						(s_machine_address const *)address->data) != NONE)
					{
						long channel = network_observer_find_channel_by_machine(observer, 3,
							(s_session_machine_address const *)address->data);
						if (channel != NONE && *(long *)((byte *)observer + channel * 0x528 + 0xa8) == 7)
							connected = true;
					}
					address->data[7] = connected;
				}
			}
		}
	}
}

#endif

#if GAME_BUILD
extern dword g_510ca4, g_510ca8;
struct s_surface_description;
s_surface_description *function_192e60(long index);
void utf8_string_to_utf16_string(char const *source, word *destination, long destination_count);

// Retail 0x195a40, for the game build only (not matched): it clears and fills
// the game results object, which only the game build has as one object
// (include/game_results_object.h); &g_510cb0 is its base there.
void function_195a40(void)
{
    byte *results = (byte *)&g_510cb0;
    memset(results, 0, 0xdcd8);
    g_510ca4 = 0;
    g_510ca8 = (long)time(NULL);
    if (g_55e4d0[g_4e9ae8->engine_index])
    {
        byte *options = (byte *)g_4e6948;
        *(long *)(results + 0x130) = *(long *)(options + 0x10);
        *(long *)(results + 0x134) = *(long *)(options + 0x14);
        *(long *)(results + 4) = *(long *)(options + 0x138);
        if (*(long *)(options + 0x138) != NONE)
        {
            byte *variant = (byte *)function_192e60(*(long *)(options + 0x138));
            if (variant)
            {
                long mode = *(long *)variant;
                results[0x12a] = mode == 5;
                results[0x128] = mode == 5 || mode == 2 || mode == 4;
                results[0x129] = mode == 5 || mode == 3 || mode == 4;
                for (long i = 0; i < 9; ++i)
                    utf8_string_to_utf16_string((char const *)(variant + 0xc + i * 0x10),
                        (word *)(results + 8 + i * 0x20), 0x10);
            }
        }
        *(long *)(results + 0x130) = *(long *)(options + 0x10);
        *(long *)(results + 0x134) = *(long *)(options + 0x14);
        memcpy(results + 0x138, options + 0x13c, 0x130);
        *(long *)(results + 0x268) = *(long *)(options + 0x20);
        memcpy(results + 0x26c, options + 0x24, 0x104);
        for (long i = 0; i < 16; ++i)
        {
            byte *source = options + 0x2dc + i * 0xe4;
            byte *record = results + 0x384 + i * 0xa4;
            record[0] = source[0];
            if (record[0])
            {
                memcpy(record + 2, source + 0xe, 12);
                memcpy(record + 0x10, source + 0x1c, 0x90);
                record[1] = function_199250((s_address_table *)results, source + 8);
                if (record[1] == 0xff) record[1] = function_1991f0((s_address_table *)results, source + 8);
            }
        }
        results[0x12b] = results[0x180] & 1;
        if (results[0x12b])
        {
            for (long i = 0; i < 16; ++i)
            {
                byte *record = results + 0x384 + i * 0xa4;
                long team = *(char *)(record + 0x8c);
                if (!record[0] || team == NONE) continue;
                byte *entry = results + 0xdc4 + team * 0x18;
                if (entry[0]) continue;
                entry[0] = 1;
                entry[1] = 0xff;
                *(short *)(entry + 2) = 0;
                *(short *)(entry + 4) = NONE;
                *(long *)(entry + 8) = NONE;
                memset(entry + 0xc, 0, 12);
                if (results[0x12a] && memcmp(record + 0x80, g_440070, 12))
                {
                    memcpy(entry + 0xc, record + 0x80, 12);
                    *(long *)(entry + 8) = *(long *)(record + 0x9c);
                    *(short *)(entry + 4) = *(short *)(record + 0x9a);
                }
            }
        }
        byte *session = *(byte **)((byte *)g_4cf780 + 0xc);
        bool local_host = false;
        if (session && simulation_watcher_find_machine((s_simulation_world_owner *)g_4cf780,
            (s_machine_address const *)g_4cf7cc) != NONE)
            local_host = !memcmp(session + 0x62 + *(long *)(session + 0x40) * 0x10c, g_4cf7cc, 6);
        for (long i = 0; i < 16; ++i)
        {
            byte *address = results + 0xdc24 + i * 11;
            if (!address[6]) continue;
            session = *(byte **)((byte *)g_4cf780 + 0xc);
            bool remote_host = session && simulation_watcher_find_machine((s_simulation_world_owner *)g_4cf780,
                (s_machine_address const *)address) != NONE &&
                !memcmp(session + 0x62 + *(long *)(session + 0x40) * 0x10c, address, 6);
            address[8] = remote_host;
            address[9] = remote_host;
            if (local_host && remote_host) address[7] = 1;
            else if (local_host || remote_host)
            {
                s_network_observer *observer = *(s_network_observer **)((byte *)g_4cf780 + 8);
                long channel = NONE;
                if (observer && simulation_watcher_find_machine((s_simulation_world_owner *)g_4cf780,
                    (s_machine_address const *)address) != NONE)
                    channel = network_observer_find_channel_by_machine(observer, 3, (s_session_machine_address const *)address);
                address[7] = channel != NONE && *(long *)((byte *)observer + channel * 0x528 + 0xa8) == 7;
            }
            else address[7] = 0;
        }
        results[0] = 1;
        if (g_4e6948->mode != 4)
        {
            g_510ca0 = true;
            g_510ca1 = false;
            function_196470();
            function_196780();
        }
    }
}

#endif

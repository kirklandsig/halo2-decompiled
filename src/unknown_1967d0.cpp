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

#include "online_round_state.h"

long __stdcall function_73b10(long a, long b);
void function_73ca0(byte *results);
void __stdcall function_b3e90(byte *results);
void function_232d77(void);

#include "unknown_157450.h"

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
		byte unknown00[0x70];
		byte team_identity[12];
		char team_index;
		byte unknown7d[0xd];
		short unknown8a;
		long unknown8c;
	} configuration;
	char rank;
	byte unknowna1[3];
};

/* inline copies of game_engine_team_is_active (0x161e60) and of the team
   score (0x1587f0), which retail inlines here */
static __forceinline bool team_is_active_195ed0(long team)
{
	bool result = false;

	if (function_x340af0() && team >= 0 && team < 8)
	{
		result = (function_xaee93d()->team_mask & (1 << team)) != 0;
	}
	return result;
}

static __forceinline long team_score_195ed0(long team)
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
// The teams flag is re-read after every store into a player record or team entry, which MSVC does only when the
// flag and the stored data are one object: the records are written through the results object's input entries
// (the same bytes input_device() returns). Loop 1 is a while loop, both file-local team helpers are forced inline
// (this function is their only caller), the rank loop's team is a short, and the third team-score read is the call
// to 0x1587f0 that retail keeps out of line.
// @retail 0x195ed0
void function_195ed0(void)
{
	if (g_510ca0 && !g_510cb1)
	{
		if (!g_511020.flag)
		{
			function_199460();
		}
		long team = 0;
		while (team < 16)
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
			team++;
		}
		for (long index = 0; index < 16; index++)
		{
			s_machine_player *player = machine_player_try_get(index);

			if (player)
			{
				s_results_player_195ed0 *record = (s_results_player_195ed0 *)((s_input_device_view *)((byte *)g_game_results.input.entries + 4) + index);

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
				short team = ranking.teams[rank];
				s_input_entry *entry = &g_511a74[team];

				entry->unknown01 = ranking.team_ranks[rank] / 2;
				entry->value = (short)(team_score_195ed0(team) < 0 ? 0 : (team_score_195ed0(team) > 0x7fff ? 0x7fff : function_1587f0(team)));
			}
			for (rank = 0; rank < ranking.player_count; rank++)
			{
				((s_results_player_195ed0 *)((s_input_device_view *)((byte *)g_game_results.input.entries + 4) + (ranking.players[rank] & 0xffff)))->rank = ranking.player_ranks[rank] / 2;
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

#define g_515c34 (*(s_196d20_sample (*)[1000])g_game_results.samples)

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

#include "matchmaking_hopper.h"
#include "unknown_067e10.h"

s_surface_description *function_192e60(long index);
bool function_193470(s_surface_description *p);
bool function_1934b0(s_surface_description *p);
void utf8_string_to_utf16_string(char const *source, word *destination, long destination_count);

static inline s_machine_address results_host_machine(byte const *address)
{
	return *(s_machine_address const *)(address + 0xa);
}

/* whether the machine at this address is the host of the session's game */
static inline bool results_machine_is_host(byte const *address)
{
	bool result = false;
	byte *session = *(byte **)((byte *)g_4cf780 + 0xc);

	if (session && simulation_watcher_find_machine((s_simulation_world_owner *)g_4cf780, (s_machine_address const *)address) != NONE)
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
	s_network_observer *observer = *(s_network_observer **)((byte *)g_4cf780 + 8);

	if (observer && simulation_watcher_find_machine((s_simulation_world_owner *)g_4cf780, (s_machine_address const *)address) != NONE)
	{
		long channel = network_observer_find_channel_by_machine(observer, 3, (s_session_machine_address const *)address);

		if (channel != NONE && *(long *)((byte *)observer + channel * 0x528 + 0xa8) == 7)
			result = true;
	}
	return result;
}

/* starts the game results: clears them and fills in the options, the players, the teams and the machines */
// score 265 (was 265): the first body below; what differs and what was tried follow.
// First body, from the listing (2026-12-17; unmatched, 265 in a build with stand-in SDK headers). The variant tests are 0x193470 and 0x1934b0, inlined. Left: retail
// computes the two flags they give in ECX and stores CL, ours stores 0 or 1 to each byte; and the team entry's setup, where
// retail keeps the team times 3 in EBX for the store to unknown04. g_510ca4 and g_510ca8 are fields of the results object: as
// symbols of their own the entry block's stores come out in another order. The player records are read as
// s_results_player_195ed0, as 0x195ed0 reads them: s_input_device_view keeps the identity and the configuration in one
// array that starts elsewhere. The options copy runs from unknown13c over the named fields up to +0x26c.
// Lab notes (2026-12-17, stand-in SDK headers, reduced image unless "full" is said; lock/dist/sem). On the first body of #2194
// (4c409ee), not this one: each variant flag computed in a `long` local of its own (one-use locals, match-only) gives retail's
// xor / mov 1 / mov [..],cl and 2/2/0 (full: nothing lost), against 264 without them. On that 2 the one difference is at +0x217:
// retail computes the second team * 3 (`lea ebx,[ecx+ecx*2]`) ahead of the address of unknown08 (`lea eax,[eax*8+..]`), ours
// after it. The scheduler has the two tied; retail's order needs the long store at +8 and the word store at +4 of the team entry
// not to alias, or the second team * 3 created ahead of the +8 address. About 160 forms leave it: either store first, chained
// stores, team or slot at each index, entry or table at each store, index locals, a value pointer, memset, helpers by pointer
// and by reference, the team loop in an inline function (394), the whole body through a local pointer to the results (138-146),
// unsigned types and the header table's type. On this body: the team index as long, char or short 265/263/266 (long kept: retail
// sign-extends once and compares ECX), unknown08 and unknown04 stored in the other order 265, unknown04 through g_511a74[team] 281.
// M3 lane 5 r342 (fast screen with 0x196470, 0x196780, 0x1967d0 and 0x195ed0, all MATCH each run; control 265, 1100 B). The
// host copy: a reference to the returned value, the compare in a helper taking it by const reference or by value, a nested
// local-machine wrapper, an out-parameter getter, a pointer compare helper, the copy assigned after its declaration, 265 each.
// The two variant flags on this body: long locals 286 (1116 B, test / setne), `? true : false` 286, `!= false` 286,
// `(long)f != 0` 286, bool locals 231 (1087 B, an 8-bit xor), the destination written as a byte 265; a long local for each
// and the destination written as a byte, 173 at 1100 B, with retail's xor / mov 1 / mov [..],cl. File-local copies of the two
// tests (diagnostic): if / return 231, a ternary 265, a result variable 248 (1084 B), a switch 240, a long return 286, a byte
// return with a bool destination 273 (1103 B) and with a byte destination 265; a long return with a long local and a byte
// destination 173. On that 173, the team entry: a char local for the team index beside the long one and unknown04 stored
// through g_511a74[<the char>] gives 4 (1100 B, first +0xc4, retail's 0x14 frame and its second team * 3); the entry pointer
// with g_511a74[team].unknown04 163 (1084 B); every field by index 163; a char team alone 182 (a byte compare with 0xff);
// char with unknown04 by index 160; the configuration field read again for unknown04 203 (1116 B). On the 4: unknown04
// cleared first 5, copied first 94, both 95; the two clears chained 4 and 5; the variant's names through a pointer local, or
// a source cursor stepped in the loop, 2 (first +0x218: the one difference named above, the two lea swapped). On the 2: a
// pointer to unknown04 formed after the memset 166; an entry pointer by the char index for unknown04 174 (declared first or
// second); both id stores by index 184; the two stores of a pair in a helper taking the two field pointers 83 (1102 B), the
// first pair alone 2 (the same code); unknown04 stored by a helper taking the index, long with the long team 161 (1084 B),
// long with the char 2 (the same code), char or short 171 (1105 B). In the scheduler's ordering the two lea tie at 10
// (height 9 with one successor against height 8 with two) and the earlier-generated one goes first; the +8 store ranks one
// above the +4 store, which waits for it. Every form here is a one-use local, a second local for one value or a pointer
// local to a field, so none is kept without a match. Body unchanged.
// M3 lane 16 r287 (the same fast screen plus 0x193470, 0x1934b0 and 0x192e60, all MATCH each run; control 265, 1100 B).
// The order of the two team locals decides the 4: the char declared first and the long taken from it, or both read from
// the field with the char first, 4; the long first and the char cast from it, at the top or inside the block, 173
// (1105 B, a second movsx); the long first and the char read from the field, at the top or inside the block, 199 (1116 B).
// With the names pointer the char-first form is the 2 above. On that 2: unknown04 cleared first 3 (the lea pair then in
// retail's order but the two clears swapped: the clears keep their source order, so retail's source clears +8 first); the
// entry by the char index and unknown04 by the long 161 (1084 B, one team * 3 for all); the test alone by the char index
// 161; a short beside the long in place of the char 196 (1114 B); the +8 clear as a 4-byte memset of 0xff 2 (the same
// code) and with unknown04 cleared first 3; the two clears in one comma statement 2. The two flags without locals:
// `? 1 : 0` to a byte destination 286 (1116 B), `(byte)(long)` of the call 265. Body unchanged.
// M3 lane 15 r246 (fast screen with 0x196470, 0x196780, 0x1967d0 and 0x195ed0, all MATCH each run; control 265, 1100 B,
// aligned rows 129): file-local copies of the two variant tests returning `long`, stored into the flags as bytes with no
// local, 265 (the same code: the inlined value is still stored as 0 then 1 in the arm, so only a named local keeps it in a
// register); the team test nested as 0x195ed0 has it (`if (team != NONE)`, the entry, then `if (!entry->active)`) 309 (1054
// B, first +0x3b); both player-loop counters `long` 290 (1084 B, aligned 165); the team loop's record reached through the
// input view as 0x195ed0 forms it 265 (the same code); the address loop's counter `long` 259 (1109 B, aligned 207: not a
// gain). Body unchanged.
// M3 lane 16 r289 (fast screen with 0x196470, 0x196780, 0x1967d0 and 0x195ed0, all MATCH each run; control 265, 1100 B).
// On the 2 form (flag locals, names pointer, char-first team), the two flag bytes declared `byte` in the results
// header in place of the byte casts at the stores 2 (same code). On that: the +8 clear through the long index 184
// (first +0x2, frame back to 0x10); the copy arm's +4 store through the entry 134 (first +0x1a8); the +4 clear through
// the entry 151 (1105 B); the entry pointer taken from a reference to the table element 2 (same code); the copy arm's
// +4 store through the long index 154 (1087 B). The two lea stay in our order. Body unchanged.
// M3 lane GA r177 (21 compiled untried fast trials across 2 batches with all 12 peers 0x196470, 0x196780, 0x1967d0,
// 0x195ed0, 0x192e60, 0x193470, 0x1934b0, 0x199250, 0x1991f0, 0x140440, 0x83b80 and 0x75d30 MATCH every run; control
// 265 at 1100/1100 B, +0x2): on HEAD 265 (6 trials), unary `+` promotion, a 2-site file-local byte-store helper, and
// indexing the team table without the entry pointer all tie 265; bitwise `& 1` byte store 270 (1103 B); single `char`
// team cast to `long` 281 (1084 B); 2-site `bool`-store helper 286 (1116 B). On the match-only 2 lead (+0x218, 15
// trials): chained `unknown04 = (short)(entry->unknown08 = NONE)`, comma RHS, a file-local helper clearing +8 and
// returning NONE into `unknown04`, a team-table pointer local, and unsigned `word` write on `unknown04` all tie 2; a
// 2-site file-local helper storing both +8 and +4 (in either parameter order) 83 (1102 B); single `char` team cast to
// `long` 158 (1084 B); indexing +8 through `g_511a74[team]` (with or without `entry` or a `+8` pointer) 184 (frame
// 0x10); replacing the two flag locals with the 2-site byte-store helper 264. Body unchanged.
// @retail 0x195a40
void function_195a40(void)
{
	memset(&g_510cb0, 0, sizeof(g_game_results) - offsetof(s_game_results, valid));
	g_510ca4 = 0;
	g_510ca8 = (dword)time(NULL);
	if (g_55e4d0[g_4e9ae8->engine_index])
	{
		s_game_options_view const *options = g_4e6948;

		g_game_results.id_a = options->id_a;
		g_game_results.id_b = options->id_b;
		g_game_results.variant_index = options->variant_index;
		if (g_game_results.variant_index != NONE)
		{
			s_surface_description *variant = function_192e60(options->variant_index);

			if (variant)
			{
				g_game_results.flag13a = variant->type == _matchmaking_hopper_type_teams_party_of_team;
				g_game_results.flag138 = function_193470(variant);
				g_game_results.flag139 = function_1934b0(variant);
				for (long i = 0; i < k_matchmaking_hopper_language_count; i++)
					utf8_string_to_utf16_string(variant->names[i], g_game_results.names[i], 0x10);
			}
		}
		g_game_results.id_a = options->id_a;
		g_game_results.id_b = options->id_b;
		memcpy(g_game_results.options, options->unknown13c, sizeof(g_game_results.options));
		g_game_results.position_b = options->position_b;
		memcpy(g_game_results.name, options->name, sizeof(g_game_results.name));
		for (dword i = 0; i < 16; i++)
		{
			s_game_options_player const *player = &options->players[i];
			s_results_player_195ed0 *record = (s_results_player_195ed0 *)&g_game_results.players[i];

			record->active = player->active;
			if (record->active)
			{
				memcpy(record->unknown02, player->identity, sizeof(player->identity));
				memcpy(&record->configuration, player->configuration, sizeof(record->configuration));
				record->address_index = (byte)function_199250((s_address_table *)&g_510cb0, player->address);
				if (record->address_index == 0xff)
					record->address_index = (byte)function_1991f0((s_address_table *)&g_510cb0, player->address);
			}
		}
		g_510ddb = g_510e30 & 1;
		if (g_510ddb)
		{
			for (dword i = 0; i < 16; i++)
			{
				s_results_player_195ed0 *record = (s_results_player_195ed0 *)&g_game_results.players[i];

				if (record->active)
				{
					long team = record->configuration.team_index;

					if (team != NONE && !g_511a74[team].active)
					{
						s_input_entry *entry = &g_511a74[team];

						entry->active = true;
						entry->unknown01 = 0xff;
						entry->value = 0;
						memset(entry->identity, 0, sizeof(entry->identity));
						entry->unknown08 = NONE;
						entry->unknown04 = NONE;
						if (g_game_results.flag13a && memcmp(record->configuration.team_identity, g_440070, sizeof(g_440070)) != 0)
						{
							memcpy(entry->identity, record->configuration.team_identity, sizeof(entry->identity));
							entry->unknown08 = record->configuration.unknown8c;
							entry->unknown04 = record->configuration.unknown8a;
						}
					}
				}
			}
		}
		bool local_host = results_machine_is_host(g_4cf7cc);
		for (dword i = 0; i < 16; i++)
		{
			s_input_address *address = &g_51e8d4[i];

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
		g_510cb0 = true;
		if (g_4e6948->mode != 4)
		{
			g_510ca0 = true;
			g_510ca1 = false;
			function_196470();
			function_196780();
		}
	}
}


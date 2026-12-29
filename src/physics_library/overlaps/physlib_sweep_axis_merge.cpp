// @flags /O2 /GL-
// Adds the endpoints of a batch of boxes to the sorted list of one sweep axis, or removes them.
// physlib_sweep_axis_merge_runs merges new endpoints into the list. physlib_sweep_axis_remove_slots
// takes endpoints out and closes the gaps. Each box records the new positions of its endpoints
// so later queries can find them directly.

#include "physlib_sweep_batches.h"
#include "physlib_sweep_search.h"
#include "physlib_sweep_sorting.h"

// Locates an endpoint's slot in s_physlib_sweep_box::slots by axis and by end, the lower one first.
// The entries are byte offsets to match the original's code.
static const long g_physlib_sweep_endpoint_offsets[k_physlib_sweep_slot_count] =
{
	_physlib_sweep_slot_lower_x * (long)sizeof(unsigned short),
		_physlib_sweep_slot_upper_x * (long)sizeof(unsigned short),
	_physlib_sweep_slot_lower_y * (long)sizeof(unsigned short),
	_physlib_sweep_slot_upper_y * (long)sizeof(unsigned short),
	_physlib_sweep_slot_lower_z * (long)sizeof(unsigned short),
	_physlib_sweep_slot_upper_z * (long)sizeof(unsigned short)
};

// Writes an endpoint's position in the sorted list to its box. The endpoint's id selects the box,
// and the low bit of its value tells the upper end from the lower one.
inline void physlib_sweep_record_endpoint_slot(s_physlib_sweep_endpoint const *out,
	s_physlib_sweep_endpoint const *endpoints, char *boxes, long axis)
{
	long const index = out - endpoints;
	long const offset = g_physlib_sweep_endpoint_offsets[axis * 2 + (out->value & (long)k_physlib_sweep_upper_flag)];
	*(unsigned short *)((char *)((s_physlib_sweep_box *)boxes)[out->id].slots + offset) = (unsigned short)index;
}

// Merges two sorted runs of endpoints on one axis and records each moved endpoint's slot in its box.
// The first run holds the old endpoints and the second, right behind it, the new ones. The first is
// copied aside so the merge can overwrite it. The leading sentinel and any entries before the first
// new endpoint stay in place. New endpoints come first on ties.
// @retail 0x2e2190
void c_physlib_sweep_axis_editor::physlib_sweep_axis_merge_runs(char *boxes, long first_count, long second_count,
	long axis)
{
	// Each long copies an endpoint coordinate and its box index together.
	s_physlib_stack_long_array first_copy(first_count);
	first_copy.size = first_count;
	for (long index = 0; index < first_count; index++)
	{
		first_copy.data[index] = ((long *)data)[index];
	}
	s_physlib_sweep_endpoint const *first = (s_physlib_sweep_endpoint const *)first_copy.data + 1;
	s_physlib_sweep_endpoint const *second = data + first_count;
	s_physlib_sweep_endpoint *out = data + 1;
	s_physlib_sweep_endpoint const *first_end = (s_physlib_sweep_endpoint const *)first_copy.data + first_count;
	s_physlib_sweep_endpoint const *second_end = data + first_count + second_count;

	// The unchanged prefix already has the right slots.
	while (first->value < second->value)
	{
		first++;
		out++;
	}
	while (first < first_end)
	{
		if (second >= second_end)
		{
			while (first < first_end)
			{
				*out = *first;
				physlib_sweep_record_endpoint_slot(out, data, boxes, axis);
				first++;
				out++;
			}
			break;
		}
		// Both loops read before the end test. The second can read at second_end, as in the original.
		while (first->value < second->value && first < first_end)
		{
			*out = *first;
			physlib_sweep_record_endpoint_slot(out, data, boxes, axis);
			first++;
			out++;
		}
		while (first->value >= second->value && second < second_end)
		{
			*out = *second;
			physlib_sweep_record_endpoint_slot(out, data, boxes, axis);
			second++;
			out++;
		}
	}
	while (second < second_end)
	{
		*out = *second;
		physlib_sweep_record_endpoint_slot(out, data, boxes, axis);
		second++;
		out++;
	}
}

// Removes endpoints from one axis and updates the boxes of those that move. The caller supplies at
// least one slot to remove. The slots are sorted so that one pass can close the gaps. Even endpoints
// before the first gap need new box indices because the boxes have already moved.
// @retail 0x2e2370
void c_physlib_sweep_axis_editor::physlib_sweep_axis_remove_slots(char *boxes, s_physlib_removed_slots *removed, long axis, s_physlib_box_renumbering const *renumbering)
{
	s_physlib_slot_order order = {};
	if (removed->count > 1)
	{
		physlib_sweep_sort_slots(removed->indices, 0, removed->count - 1, order);
	}
	long const removed_count = removed->count;
	// The first removed slot is the first destination for a surviving endpoint.
	long out = removed->indices[0];
	long const count = size;
	long next = 1;
	long index;
	for (index = 1; index < out; index++)
	{
		unsigned short *box_index = &data[index].id;
		*box_index = renumbering->new_index[*box_index];
	}

	// Each run after a gap moves down to the first free slot.
	while (index < count)
	{
		long end;
		if (next < removed_count)
		{
			end = removed->indices[next];
			next++;
		}
		else
		{
			end = count;
		}
		for (index++; index < end; index++, out++)
		{
			data[out] = data[index];
			s_physlib_sweep_endpoint *endpoint = &data[out];
			endpoint->id = renumbering->new_index[endpoint->id];
			long const offset = g_physlib_sweep_endpoint_offsets[axis * 2 + (endpoint->value & (long)k_physlib_sweep_upper_flag)];
			*(unsigned short *)((char *)((s_physlib_sweep_box *)boxes)[endpoint->id].slots + offset) = (unsigned short)out;
		}
	}
	long capacity = capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < out)
	{
		capacity *= 2;
		physlib_array_set_capacity(this, out >= capacity ? out : capacity, sizeof(s_physlib_sweep_endpoint));
	}
	size = out;
}

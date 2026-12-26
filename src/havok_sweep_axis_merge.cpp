// @flags /O2 /GL-
// Batch changes move endpoints in the sorted list for one sweep axis. Each box records
// the new positions of its endpoints so later queries can find them directly.

#include "havok_sweep_batches.h"
#include "havok_sweep_search.h"
#include "havok_sweep_origin_shift.h"

// Byte offsets of the lower and upper slots for x, y and z, in that order.
// The box stores its six slots in the order lower y, lower z, upper y, upper z, lower x, upper x.
static const long g_havok_sweep_endpoint_offsets[6] = {8, 10, 0, 4, 2, 6};

inline void havok_sweep_record_endpoint_slot(s_havok_sweep_endpoint const *out,
	s_havok_sweep_endpoint const *endpoints, char *objects, long axis)
{
	long const index = out - endpoints;
	long const offset = g_havok_sweep_endpoint_offsets[axis * 2 + (out->value & 1)];
	*(unsigned short *)(objects + out->id * 16 + offset) = (unsigned short)index;
}

// Copy the old run aside so the merge can overwrite it. Leave the leading sentinel
// and any entries before the first new endpoint in place. New endpoints come first on ties.
// @retail 0x2e2190
void c_havok_sweep_axis_editor::havok_sweep_axis_merge_runs(char *objects, long first_count, long second_count, long axis)
{
	s_havok_stack_long_array first_copy(first_count);
	first_copy.size = first_count;
	for (long index = 0; index < first_count; index++)
	{
		first_copy.data[index] = ((long *)data)[index];
	}
	s_havok_sweep_endpoint const *first = (s_havok_sweep_endpoint const *)first_copy.data + 1;
	s_havok_sweep_endpoint const *second = data + first_count;
	s_havok_sweep_endpoint *out = data + 1;
	s_havok_sweep_endpoint const *first_end = (s_havok_sweep_endpoint const *)first_copy.data + first_count;
	s_havok_sweep_endpoint const *second_end = data + first_count + second_count;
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
				havok_sweep_record_endpoint_slot(out, data, objects, axis);
				first++;
				out++;
			}
			break;
		}
		// Both loops read before the end test. The second can read at second_end, as in the original.
		while (first->value < second->value && first < first_end)
		{
			*out = *first;
			havok_sweep_record_endpoint_slot(out, data, objects, axis);
			first++;
			out++;
		}
		while (first->value >= second->value && second < second_end)
		{
			*out = *second;
			havok_sweep_record_endpoint_slot(out, data, objects, axis);
			second++;
			out++;
		}
	}
	while (second < second_end)
	{
		*out = *second;
		havok_sweep_record_endpoint_slot(out, data, objects, axis);
		second++;
		out++;
	}
}

// Sort the slots to remove and close the gaps in one pass. Even endpoints before the
// first gap need new box indices because the boxes have already moved.
// @retail 0x2e2370
void c_havok_sweep_axis_editor::havok_sweep_axis_remove_slots(char *objects, s_havok_removed_slots *removed, long axis, s_havok_box_renumbering const *renumbering)
{
	s_havok_slot_order order = {};
	if (removed->count > 1)
	{
		havok_sweep_sort_slots(removed->indices, 0, removed->count - 1, order);
	}
	long const removed_count = removed->count;
	// The first removed slot is the first destination for a surviving endpoint.
	long out = removed->indices[0];
	long const count = size;
	long next = 1;
	long index;
	for (index = 1; index < out; index++)
	{
		unsigned short *object = &data[index].id;
		*object = renumbering->new_index[*object];
	}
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
			s_havok_sweep_endpoint *endpoint = &data[out];
			endpoint->id = renumbering->new_index[endpoint->id];
			long const offset = g_havok_sweep_endpoint_offsets[axis * 2 + (endpoint->value & 1)];
			*(unsigned short *)(objects + endpoint->id * 16 + offset) = (unsigned short)out;
		}
	}
	long capacity = capacity_and_flags & k_havok_array_capacity_mask;
	if (capacity < out)
	{
		capacity *= 2;
		havok_array_set_capacity(this, out >= capacity ? out : capacity, sizeof(s_havok_sweep_endpoint));
	}
	size = out;
}

// @flags /O2 /GL- /GX
// The sweep finds overlaps that begin or end when a batch of boxes changes.
// It reports box pairs to the caller and tracks grid cell membership separately.

#include "havok_sweep_batches.h"
#include "havok_sweep_search.h"

// The sort includes both ends of the range and orders entries by their lower x slot.
void __cdecl havok_sweep_sort_start_slots(s_havok_sweep_sort_entry *entries, int low, int high, c_havok_sweep_endpoint_search order);

__forceinline void havok_sweep_append_open_interval(s_havok_long_array &array, long value)
{
	if (array.size == (long)(array.capacity_and_flags & k_havok_array_capacity_mask))
	{
		havok_array_double_capacity(&array, sizeof(long));
	}
	array.data[array.size] = value;
	array.size++;
}

// The search returns -1 when the cell does not contain the box.
__forceinline long havok_sweep_batch_find_box(s_havok_sweep_grid_cell const *cell, unsigned short id)
{
	for (long index = 0; index < cell->boxes.size; index++)
	{
		if (cell->boxes.data[index] == id)
		{
			return index;
		}
	}
	return -1;
}

// An odd owner encodes a byte offset into the grid cell array with the low bit set.
// A cell overlap changes its box list instead of producing a pair.
__forceinline void havok_sweep_batch_record_overlap(c_havok_axis_sweep *sweep, s_havok_sweep_overlap_pair &pair, long other, unsigned short id,
	s_havok_sweep_pair_array *pairs, s_havok_sweep_pair_change change)
{
	if ((other & 1) == 0)
	{
		pair.second = other;
		pairs->append(pair);
	}
	else
	{
		s_havok_sweep_grid_cell *cell = (s_havok_sweep_grid_cell *)((char *)sweep->cells + (other & ~1));
		if (change.starting)
		{
			cell->boxes.append(id);
		}
		else
		{
			cell->boxes.remove_at(havok_sweep_batch_find_box(cell, id));
		}
	}
}

// Reports overlaps that begin or end with the batch and updates grid cell membership.
// Visits boxes in order of lower x slot and tests overlapping x intervals on y and z.
// In the batch, value holds the slot. In the open list it holds a coordinate with a flag for untested intervals.
// @retail 0x2e2f70
void c_havok_sweep_batches::havok_sweep_report_batch_pairs(s_havok_sweep_endpoint *endpoints, long count, s_havok_sweep_pair_array *pairs,
	s_havok_sweep_pair_change change)
{
	c_havok_sweep_endpoint_search order = {};
	if (count > 1)
	{
		long const last = count - 1;
		havok_sweep_sort_start_slots((s_havok_sweep_sort_entry *)endpoints, 0, last, order);
	}
	s_havok_stack_long_array open(0x100);
	long cursor = 1;
	for (long remaining = count; remaining > 0; remaining--)
	{
		long const id = endpoints->id;
		s_havok_sweep_box const &box = elements.data[id];
		s_havok_sweep_endpoint own = axes[0].data[box.slots[_havok_sweep_slot_lower_x]];
		// Bit 1 marks open intervals whose lower endpoints the sweep passes between batch boxes.
		if (cursor != box.slots[_havok_sweep_slot_lower_x])
		{
			do
			{
				s_havok_sweep_endpoint entry = axes[0].data[cursor];
				if ((entry.value & 1) == 0)
				{
					entry.value |= 2;
					havok_sweep_append_open_interval(open, *(long *)&entry);
				}
				else
				{
					long *found = open.data;
					while (((s_havok_sweep_endpoint *)found)->id != entry.id)
					{
						found++;
					}
					long const index = found - open.data;
					open.size--;
					open.data[index] = open.data[open.size];
				}
				cursor++;
			} while (cursor != box.slots[_havok_sweep_slot_lower_x]);
		}
		s_havok_sweep_overlap_pair pair;
		pair.first = (long *)box.owner;
		// Earlier batch boxes have already tested this box, so their copies have bit 1 clear.
		long const open_count = open.size;
		for (long i = 0; i < open_count; i++)
		{
			s_havok_sweep_endpoint const &entry = *(s_havok_sweep_endpoint const *)&open.data[i];
			if (entry.value & 2)
			{
				s_havok_sweep_box const &other = elements.data[entry.id];
				unsigned long apart;
				havok_sweep_has_yz_gap(box, other, apart);
				if (!apart)
				{
					havok_sweep_batch_record_overlap(this, pair, elements.data[entry.id].owner, id, pairs, change);
				}
			}
		}
		// Scan ahead without moving the sweep cursor past the next batch box.
		for (long k = ++cursor; k < box.slots[_havok_sweep_slot_upper_x]; k++)
		{
			s_havok_sweep_endpoint const &entry = axes[0].data[k];
			if ((entry.value & 1) == 0)
			{
				s_havok_sweep_box const &other = elements.data[entry.id];
				unsigned long apart;
				havok_sweep_has_yz_gap(box, other, apart);
				if (!apart)
				{
					havok_sweep_batch_record_overlap(this, pair, elements.data[entry.id].owner, id, pairs, change);
				}
			}
		}
		own.value &= ~2;
		havok_sweep_append_open_interval(open, *(long *)&own);
		endpoints++;
	}
}

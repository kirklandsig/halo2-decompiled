// @flags /O2 /GL- /GX
// Reports the overlaps that begin or end when a batch of boxes enters or leaves the sweep, the physics
// library's search for overlapping bounding boxes.
// Start with physlib_sweep_report_batch_pairs at the end. It scans the sorted box ends along x and tests the
// boxes it meets on y and z. The caller gets pairs of box owners, which can be bodies or query volumes.
// Each grid cell marks a boundary on x and keeps a list of the boxes across it instead.
// A slot is an endpoint's position in the sorted list of its axis.

#include "physlib_sweep_batches.h"
#include "physlib_sweep_search.h"

enum
{
	// Number of packed endpoints before the open list needs to grow.
	k_physlib_sweep_initial_open_capacity = 0x100,
	// Set in the value of an open interval that still has to be tested against the current batch box.
	k_physlib_sweep_open_untested_flag = 2
};

// Sorts entries[low] through entries[high], both included, by their lower x slot. The function stands in
// physlib_sweep_queries.cpp. The order object is empty and only passed on.
void __cdecl physlib_sweep_sort_start_slots(s_physlib_sweep_sort_entry *entries, int low, int high, c_physlib_sweep_endpoint_search order);

// Appends an endpoint to the open list and grows the list if it is full. packed_endpoint holds the
// two words of an s_physlib_sweep_endpoint in one long.
__forceinline void physlib_sweep_append_open_interval(s_physlib_long_array &array, long packed_endpoint)
{
	if (array.size == (long)(array.capacity_and_flags & k_physlib_array_capacity_mask))
	{
		physlib_array_double_capacity(&array, sizeof(long));
	}
	array.data[array.size] = packed_endpoint;
	array.size++;
}

// Returns the position of the box with index id in the cell's list, or -1 if the box is absent.
__forceinline long physlib_sweep_batch_find_box(s_physlib_sweep_grid_cell const *cell, unsigned short id)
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

// Records one overlap that begins or ends. id is the index of the batch box. Two ordinary boxes give a pair of owners.
// If the other box is a grid cell, the cell's list gains or loses the batch box instead.
// An odd other_owner marks a cell. Without the low bit it is the byte offset into the array of cells.
__forceinline void physlib_sweep_batch_record_overlap(c_physlib_axis_sweep *sweep, s_physlib_sweep_overlap_pair &pair, long other_owner, unsigned short id,
	s_physlib_sweep_pair_array *pairs, s_physlib_sweep_pair_change change)
{
	if ((other_owner & k_physlib_sweep_cell_flag) == 0)
	{
		pair.second = other_owner;
		pairs->append(pair);
	}
	else
	{
		s_physlib_sweep_grid_cell *cell = (s_physlib_sweep_grid_cell *)((char *)sweep->cells + (other_owner & ~k_physlib_sweep_cell_flag));
		if (change.starting)
		{
			cell->boxes.append(id);
		}
		else
		{
			cell->boxes.remove_at(physlib_sweep_batch_find_box(cell, id));
		}
	}
}

// Reports overlaps that begin or end with the batch and updates grid cell membership.
// Visits the batch boxes in order of lower x slot. The open list holds the intervals that start before
// the current box and still overlap it on x. A forward scan finds those that start inside it. Both
// searches then test y and z.
// The batch has one entry per box, with the lower x slot in value and the index of the box in id.
// In the open list only bit 1 of value is read. It is a flag, written over that bit of the coordinate.
// It is set for an interval that still has to be tested against the current box. An earlier
// batch box has met the current one in its own forward scan, so its entry has the bit clear.
// @retail 0x2e2f70
void c_physlib_sweep_batches::physlib_sweep_report_batch_pairs(s_physlib_sweep_endpoint *batch, long count, s_physlib_sweep_pair_array *pairs,
	s_physlib_sweep_pair_change change)
{
	c_physlib_sweep_endpoint_search order = {};
	if (count > 1)
	{
		long const last = count - 1;
		// The lower x slot occupies the sort key in each entry.
		physlib_sweep_sort_start_slots((s_physlib_sweep_sort_entry *)batch, 0, last, order);
	}

	// Each long in the open list packs the coordinate and box index of one endpoint.
	s_physlib_stack_long_array open(k_physlib_sweep_initial_open_capacity);
	long cursor = 1; // Slot 0 holds the lower sentinel, which comes before all box endpoints even on ties.
	for (long remaining = count; remaining > 0; remaining--)
	{
		long const id = batch->id;
		s_physlib_sweep_box const &box = elements.data[id];
		s_physlib_sweep_endpoint own = axes[0].data[box.slots[_physlib_sweep_slot_lower_x]];
		// On the way to the next batch box, a lower endpoint opens an interval and an upper endpoint closes one.
		if (cursor != box.slots[_physlib_sweep_slot_lower_x])
		{
			do
			{
				s_physlib_sweep_endpoint entry = axes[0].data[cursor];
				if ((entry.value & k_physlib_sweep_upper_flag) == 0)
				{
					entry.value |= (long)k_physlib_sweep_open_untested_flag;
					physlib_sweep_append_open_interval(open, *(long *)&entry);
				}
				else
				{
					long *found = open.data;
					while (((s_physlib_sweep_endpoint *)found)->id != entry.id)
					{
						found++;
					}
					long const index = found - open.data;
					open.size--;
					open.data[index] = open.data[open.size];
				}
				cursor++;
			} while (cursor != box.slots[_physlib_sweep_slot_lower_x]);
		}

		// The open list already accounts for x, so only y and z can rule out a pair.
		s_physlib_sweep_overlap_pair pair;
		pair.first = (long *)box.owner;
		long const open_count = open.size;
		for (long i = 0; i < open_count; i++)
		{
			s_physlib_sweep_endpoint const &entry = *(s_physlib_sweep_endpoint const *)&open.data[i];
			if (entry.value & k_physlib_sweep_open_untested_flag)
			{
				s_physlib_sweep_box const &other = elements.data[entry.id];
				unsigned long apart;
				physlib_sweep_has_yz_gap(box, other, apart);
				if (!apart)
				{
					physlib_sweep_batch_record_overlap(this, pair, elements.data[entry.id].owner, id, pairs, change);
				}
			}
		}

		// Scan ahead without moving the sweep cursor past the next batch box.
		for (long k = ++cursor; k < box.slots[_physlib_sweep_slot_upper_x]; k++)
		{
			s_physlib_sweep_endpoint const &entry = axes[0].data[k];
			if ((entry.value & k_physlib_sweep_upper_flag) == 0)
			{
				s_physlib_sweep_box const &other = elements.data[entry.id];
				unsigned long apart;
				physlib_sweep_has_yz_gap(box, other, apart);
				if (!apart)
				{
					physlib_sweep_batch_record_overlap(this, pair, elements.data[entry.id].owner, id, pairs, change);
				}
			}
		}
		own.value &= ~(long)k_physlib_sweep_open_untested_flag;
		physlib_sweep_append_open_interval(open, *(long *)&own);
		batch++;
	}
}

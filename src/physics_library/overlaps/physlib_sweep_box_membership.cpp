// @flags /O2 /GL- /GX
// Adds one box to the three-axis sweep, the physics library's search for overlapping boxes, or removes one,
// and reports the overlaps that begin or end.
// Start with physlib_sweep_add_box or physlib_sweep_remove_box. Both call
// physlib_sweep_mark_x_overlaps to find candidates before testing y and z.
// Each ordinary box stores its owner's address. A grid box stores a byte offset into cells with its low bit set.
// The sweep reports pairs of owners for ordinary boxes and keeps a separate list of boxes in each grid cell.
// A grid cell marks one boundary between intervals on x, not the interval itself. Its box is one quantized
// step wide, and its list holds the boxes that overlap that box.
// A slot is an endpoint's position in the sorted list of its axis.

#include "physlib_sweep_search.h"
#include "sweep_index_updater.h"

// An empty byte lets the overlap scan skip eight boxes at once.
enum
{
	k_physlib_sweep_boxes_per_byte = 1 << k_physlib_sweep_byte_shift,
	k_physlib_sweep_byte_mask = (1 << k_physlib_sweep_boxes_per_byte) - 1
};

// Returns the number of boxes in the sweep. This includes the boxes of the grid cells and the sentinel.
inline long physlib_sweep_get_box_count(c_physlib_axis_sweep const &sweep)
{
	return sweep.elements.size;
}

// Returns the position of the box in the cell's list, or -1 if the box is absent.
__forceinline long physlib_sweep_find_cell_member(s_physlib_sweep_grid_cell const *cell, unsigned short box_index)
{
	long const count = cell->boxes.size;
	for (long index = 0; index < count; index++)
	{
		if (cell->boxes.data[index] == box_index)
		{
			return index;
		}
	}
	return -1;
}

// Marks one bit per box that overlaps the given x interval. The scan first finds boxes that span
// the lower endpoint, then adds boxes that start before the upper endpoint.
__forceinline void physlib_sweep_mark_x_overlaps(c_physlib_axis_sweep *sweep, int count, int low_value, int low_slot, int high_slot, long *bits)
{
	// Both callers reserve an extra block because the clear always writes a full final block.
	physlib_sweep_clear_flag_blocks(bits, count >> k_physlib_sweep_byte_shift);
	s_physlib_sweep_endpoint *data = sweep->axes[0].data;
	s_physlib_sweep_endpoint *endpoint = data + 1;
	if (sweep->boundary_count)
	{
		// Select the last grid boundary whose original coordinate is at or below low_value.
		// If there is none, scan from just after the sentinel. Otherwise mark the cell's box and the boxes
		// on its list. Clear the marks of boxes that start between the two endpoints of the cell's box.
		// The scan starts just after the lower endpoint and marks those boxes when it reaches them.
		int const boundary = low_value >> (k_physlib_sweep_coordinate_bits - sweep->cell_shift);
		if (boundary > 0)
		{
			s_physlib_sweep_grid_cell *cell = &sweep->cells[boundary - 1];
			physlib_sweep_toggle_box_bit(bits, cell->box);
			unsigned short *held = cell->boxes.data;
			int remaining = cell->boxes.size;
			int &left = remaining;
			left--;
			for (; left >= 0; left--)
			{
				physlib_sweep_toggle_box_bit(bits, *held);
				held++;
			}
			s_physlib_sweep_box &cell_box = sweep->elements.data[cell->box];
			endpoint = sweep->axes[0].data + cell_box.slots[_physlib_sweep_slot_lower_x] + 1;
			{
				s_physlib_sweep_endpoint *end = sweep->axes[0].data + cell_box.slots[_physlib_sweep_slot_upper_x];
				while (endpoint < end)
				{
					if ((endpoint->value & k_physlib_sweep_upper_flag) == 0)
					{
						physlib_sweep_clear_box_bit(bits, endpoint->id);
					}
					endpoint++;
				}
			}
			data = sweep->axes[0].data;
			endpoint = data + cell_box.slots[_physlib_sweep_slot_lower_x] + 1;
		}
	}

	// Crossing both ends of a box cancels its bit. Boxes spanning low_slot keep theirs.
	s_physlib_sweep_endpoint *end = data + low_slot;
	while (endpoint < end)
	{
		physlib_sweep_toggle_box_bit(bits, endpoint->id);
		endpoint++;
	}
	// Skip the box's own lower endpoint to avoid pairing it with itself.
	endpoint++;
	{
		end = sweep->axes[0].data + high_slot;
		while (endpoint < end)
		{
			if ((endpoint->value & k_physlib_sweep_upper_flag) == 0)
			{
				physlib_sweep_toggle_box_bit(bits, endpoint->id);
			}
			endpoint++;
		}
	}
}

// Checks the marked boxes on y and z. Each overlap adds an owner pair or puts the new index
// in the overlapping grid cell's list.
__forceinline void physlib_sweep_report_new_overlaps(c_physlib_axis_sweep *sweep, long *owner, int index, long *bits,
	s_physlib_sweep_box &box, s_physlib_sweep_pair_array *pairs)
{
	s_physlib_sweep_overlap_pair pair;
	pair.first = owner;
	long *word = bits;
	s_physlib_sweep_box *group = sweep->elements.data;
	long *end = bits + (sweep->elements.size >> k_physlib_sweep_word_shift) + 1;
	for (; word < end; group += k_physlib_sweep_boxes_per_word, word++)
	{
		s_physlib_sweep_box *other = group;
		unsigned long found = *word;
		while (found)
		{
			if ((found & k_physlib_sweep_byte_mask) == 0)
			{
				other += k_physlib_sweep_boxes_per_byte;
				found >>= (long)k_physlib_sweep_boxes_per_byte;
				continue;
			}
			if (found & 1)
			{
				unsigned long apart;
				physlib_sweep_has_yz_gap(box, *other, apart);
				if (!apart)
				{
					if ((other->owner & k_physlib_sweep_cell_flag) == 0)
					{
						pair.second = other->owner;
						pairs->append(pair);
					}
					else
					{
						((s_physlib_sweep_grid_cell *)((char *)sweep->cells +
							(other->owner & ~k_physlib_sweep_cell_flag)))
							->boxes.append((unsigned short)index);
					}
				}
			}
			other++;
			found >>= 1;
		}
	}
}

// Checks the marked boxes on y and z. Each overlap adds a pair to the removal list or removes
// the departing box from a grid cell.
__forceinline void physlib_sweep_report_ended_overlaps(c_physlib_axis_sweep *sweep, long *owner, unsigned long index, long *bits,
	s_physlib_sweep_box &box, s_physlib_sweep_pair_array *const &pairs)
{
	s_physlib_sweep_overlap_pair pair;
	pair.first = owner;
	s_physlib_sweep_box *group = sweep->elements.data;
	long *word = bits;
	long *end = bits + (physlib_sweep_get_box_count(*sweep) >> k_physlib_sweep_word_shift) + 1;
	for (; word < end; group += k_physlib_sweep_boxes_per_word, word++)
	{
		s_physlib_sweep_box *other = group;
		unsigned long found = *word;
		while (found)
		{
			if ((found & k_physlib_sweep_byte_mask) == 0)
			{
				other += k_physlib_sweep_boxes_per_byte;
				found >>= (long)k_physlib_sweep_boxes_per_byte;
				continue;
			}
			if (found & 1)
			{
				unsigned long apart;
				physlib_sweep_has_yz_gap(box, *other, apart);
				if (!apart)
				{
					if ((other->owner & k_physlib_sweep_cell_flag) == 0)
					{
						pair.second = other->owner;
						pairs->append(pair);
					}
					else
					{
						s_physlib_sweep_grid_cell *cell = (s_physlib_sweep_grid_cell *)((char *)sweep->cells + (other->owner & ~k_physlib_sweep_cell_flag));
						cell->boxes.remove_at(physlib_sweep_find_cell_member(cell, (unsigned short)index));
					}
				}
			}
			other++;
			found >>= 1;
		}
	}
}

// Adds a box with the given world bounds and appends the overlaps that begin to pairs. An overlap with
// a grid cell goes to the cell's list instead.
// Inserts the six quantized endpoints and writes the new box index back to its owner.
// The sweep keeps the owner's address for later index changes.
// @retail 0x2e24b0
void c_physlib_axis_sweep::physlib_sweep_add_box(long *owner, s_physlib_bounds const *bounds,
	s_physlib_sweep_pair_array *pairs)
{
	s_physlib_bounds16 box;
	physlib_sweep_quantize_box(this, *bounds, box);
	int const index = elements.size;
	s_physlib_sweep_box &element = elements.next_slot();
	s_physlib_sweep_box *data = elements.data;
	axes[0].physlib_sweep_axis_insert_interval((long)data, index, (unsigned short)box.low[0],
		(unsigned short)box.high[0],
		&element.slots[_physlib_sweep_slot_lower_x], &element.slots[_physlib_sweep_slot_upper_x]);
	axes[1].physlib_sweep_axis_insert_interval((long)data, index, (unsigned short)box.low[1],
		(unsigned short)box.high[1],
		&element.slots[_physlib_sweep_slot_lower_y], &element.slots[_physlib_sweep_slot_upper_y]);
	axes[2].physlib_sweep_axis_insert_interval((long)data, index, (unsigned short)box.low[2],
		(unsigned short)box.high[2],
		&element.slots[_physlib_sweep_slot_lower_z], &element.slots[_physlib_sweep_slot_upper_z]);
	// The updater treats the six slots and the owner as two groups of four 16-bit lanes.
	((c_physlib_sweep_index_updater *)this)->physlib_sweep_shift_slots_up((s_physlib_sweep_box_slots *)data, index, element.slots);
	element.owner = (long)owner;
	*owner = index;
	{
		int const count = elements.size;
		s_physlib_stack_long_array overlaps((count >> k_physlib_sweep_word_shift) + k_physlib_sweep_words_per_block);
		long *bits = overlaps.data;
		physlib_sweep_mark_x_overlaps(this, count, box.low[0],
			element.slots[_physlib_sweep_slot_lower_x], element.slots[_physlib_sweep_slot_upper_x], bits);
		physlib_sweep_report_new_overlaps(this, owner, index, bits, element, pairs);
	}
}

// Removes the box's two endpoints from each axis and closes the gaps. Then updates the endpoint slots that
// the boxes store, since the endpoints after each gap have moved.
__forceinline void physlib_sweep_remove_box_endpoints(c_physlib_axis_sweep *sweep, s_physlib_sweep_box *data, unsigned long count, s_physlib_sweep_box &box)
{
	// Removal moves each coordinate and box index together as a single word.
	((c_physlib_endpoint_array_view *)&sweep->axes[0])->remove_two(
		box.slots[_physlib_sweep_slot_lower_x], box.slots[_physlib_sweep_slot_upper_x]);
	((c_physlib_endpoint_array_view *)&sweep->axes[1])->remove_two(
		box.slots[_physlib_sweep_slot_lower_y], box.slots[_physlib_sweep_slot_upper_y]);
	((c_physlib_endpoint_array_view *)&sweep->axes[2])->remove_two(
		box.slots[_physlib_sweep_slot_lower_z], box.slots[_physlib_sweep_slot_upper_z]);
	((c_physlib_sweep_index_updater *)sweep)->physlib_sweep_shift_slots_down((s_physlib_sweep_box_slots *)data, count, box.slots);
}

// Removes the owner's box and appends the overlaps that end to pairs. A grid cell that held the box loses it
// from its list instead. Finds these overlaps before removing the endpoints. The last box fills the gap in elements,
// so its owner and endpoints must all refer to its new index.
// The departing owner's index stays unchanged.
// @retail 0x2e29b0
void c_physlib_axis_sweep::physlib_sweep_remove_box(long *owner, s_physlib_sweep_pair_array *pairs)
{
	unsigned long const count = elements.size;
	unsigned long const index = *owner;
	s_physlib_sweep_box &box = elements.data[index];
	{
		s_physlib_stack_long_array overlaps(((int)count >> k_physlib_sweep_word_shift) +
			k_physlib_sweep_words_per_block);
		long *bits = overlaps.data;
		physlib_sweep_mark_x_overlaps(this, (int)count, axes[0].data[box.slots[_physlib_sweep_slot_lower_x]].value,
			box.slots[_physlib_sweep_slot_lower_x], box.slots[_physlib_sweep_slot_upper_x], bits);
		physlib_sweep_report_ended_overlaps(this, owner, index, bits, box, pairs);
	}

	physlib_sweep_remove_box_endpoints(this, elements.data, count, box);

	if (index < count - 1)
	{
		box = elements.data[count - 1];
		axes[0].data[box.slots[_physlib_sweep_slot_lower_x]].id = (unsigned short)index;
		axes[0].data[box.slots[_physlib_sweep_slot_upper_x]].id = (unsigned short)index;
		// A cell has endpoints of its own only on x. Its y and z slots refer to the sentinels.
		if ((box.owner & k_physlib_sweep_cell_flag) == 0)
		{
			axes[1].data[box.slots[_physlib_sweep_slot_lower_y]].id = (unsigned short)index;
			axes[1].data[box.slots[_physlib_sweep_slot_upper_y]].id = (unsigned short)index;
			axes[2].data[box.slots[_physlib_sweep_slot_lower_z]].id = (unsigned short)index;
			axes[2].data[box.slots[_physlib_sweep_slot_upper_z]].id = (unsigned short)index;
			*(long *)box.owner = index;
		}
		else
		{
			((s_physlib_sweep_grid_cell *)((char *)cells + (box.owner & ~k_physlib_sweep_cell_flag)))->box = (unsigned short)index;
		}

		if (boundary_count && (box.owner & k_physlib_sweep_cell_flag) == 0)
		{
			// Cell k marks boundary k + 1 along x. Include the preceding cell only if its
			// upper endpoint follows the moved box's lower endpoint.
			unsigned short const x_low_slot = box.slots[_physlib_sweep_slot_lower_x];
			unsigned short const shift = (unsigned short)(k_physlib_sweep_coordinate_bits - cell_shift);
			int first = axes[0].data[x_low_slot].value >> shift;
			if (first > 0 && elements.data[cells[first - 1].box].slots[_physlib_sweep_slot_upper_x] > x_low_slot)
			{
				first--;
			}
			int const last = (axes[0].data[box.slots[_physlib_sweep_slot_upper_x]].value >> shift) - 1;
			for (int m = first; m <= last; m++)
			{
				unsigned short const moved = (unsigned short)(count - 1);
				s_physlib_sweep_grid_cell &cell = cells[m];
				long const position = physlib_sweep_find_cell_member(&cell, moved);
				cell.boxes.data[position] = (unsigned short)index;
			}
		}
	}
	elements.resize(count - 1);
}

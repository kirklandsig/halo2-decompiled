// @flags /O2 /GL- /GX
// Havok (third-party physics library): adding a box to the three-axis sweep
// (havok_axis_sweep.h): its corners are quantized to 16 bits, its endpoints
// inserted into each axis's sorted list, and every box it overlaps reported
// as a pair (or, for a box that stands for a grid cell, added to that cell's
// list). (Its own file, not src/havok_sweep_axis_merge.cpp beside it: it needs /GX
// for the stack array it unwinds.)
#include "havok_sweep_search.h"

// moves the boxes' endpoint indices past the new ones (src/havok_sweep_box_slots.cpp)
#include "sweep_index_updater.h"

// takes two entries out of an axis's endpoints (src/havok_array_remove_two.cpp)
class c_havok_endpoint_array_view
{
public:
	long *data;
	int size;

	void remove_two(int first, int second);
};

// how many boxes a sweep holds
inline long havok_sweep_get_box_count(c_havok_axis_sweep const &sweep)
{
	return sweep.elements.size;
}

// where `value` sits in the cell's list of boxes, or -1
__forceinline long havok_sweep_find_cell_member(s_havok_sweep_grid_cell const *cell, unsigned short value)
{
	long const count = cell->boxes.size;
	for (long index = 0; index < count; index++)
	{
		if (cell->boxes.data[index] == value)
		{
			return index;
		}
	}
	return -1;
}

// one bit per box, set for the boxes whose x interval holds a box's lower
// x: the box's lower x value is `low_value`, and its endpoints sit at
// `low_slot` and `high_slot` on the x axis
__forceinline void havok_sweep_mark_x_overlaps(c_havok_axis_sweep *sweep, int count, int low_value, int low_slot, int high_slot, long *bits)
{
	havok_sweep_clear_flag_blocks(bits, count >> 3);
	s_havok_sweep_endpoint *data = sweep->axes[0].data;
	s_havok_sweep_endpoint *endpoint = data + 1;
	if (sweep->cells_used)
	{
		// start from the grid cell's box: the boxes it holds, less those
		// that start inside it
		int const slot = low_value >> (16 - sweep->cell_shift);
		if (slot > 0)
		{
			s_havok_sweep_grid_cell *cell = &sweep->cells[slot - 1];
			havok_sweep_toggle_box_bit(bits, cell->box);
			unsigned short *held = cell->boxes.data;
			int remaining = cell->boxes.size;
			int &left = remaining;
			left--;
			for (; left >= 0; left--)
			{
				havok_sweep_toggle_box_bit(bits, *held);
				held++;
			}
			s_havok_sweep_box &cell_box = sweep->elements.data[cell->box];
			endpoint = sweep->axes[0].data + cell_box.slots[4] + 1;
			{
				s_havok_sweep_endpoint *end = sweep->axes[0].data + cell_box.slots[5];
				while (endpoint < end)
				{
					if ((endpoint->value & 1) == 0)
					{
						havok_sweep_clear_box_bit(bits, endpoint->id);
					}
					endpoint++;
				}
			}
			data = sweep->axes[0].data;
			endpoint = data + cell_box.slots[4] + 1;
		}
	}
	s_havok_sweep_endpoint *end = data + low_slot;
	while (endpoint < end)
	{
		havok_sweep_toggle_box_bit(bits, endpoint->id);
		endpoint++;
	}
	// the box's own lower endpoint
	endpoint++;
	{
		end = sweep->axes[0].data + high_slot;
		while (endpoint < end)
		{
			if ((endpoint->value & 1) == 0)
			{
				havok_sweep_toggle_box_bit(bits, endpoint->id);
			}
			endpoint++;
		}
	}
}

// of the marked boxes, each that overlaps `box` on y and z too: a plain box
// is reported as a pair with `owner`, and a grid cell's box gets `index` in
// its cell's list
__forceinline void havok_sweep_report_new_overlaps(c_havok_axis_sweep *sweep, long *owner, int index, long *bits,
	s_havok_sweep_box &box, s_havok_pairs *pairs)
{
	s_havok_sweep_overlap_pair pair;
	pair.first = owner;
	long *word = bits;
	s_havok_sweep_box *group = sweep->elements.data;
	long *end = bits + (sweep->elements.size >> 5) + 1;
	for (; word < end; group += 32, word++)
	{
		s_havok_sweep_box *other = group;
		unsigned long found = *word;
		while (found)
		{
			if ((found & 0xff) == 0)
			{
				other += 8;
				found >>= 8;
				continue;
			}
			if (found & 1)
			{
				unsigned long apart;
				havok_sweep_has_yz_gap(box, *other, apart);
				if (!apart)
				{
					if ((other->owner & 1) == 0)
					{
						pair.second = other->owner;
						pairs->append(pair);
					}
					else
					{
						((s_havok_sweep_grid_cell *)((char *)sweep->cells + (other->owner & ~1)))->boxes.append((unsigned short)index);
					}
				}
			}
			other++;
			found >>= 1;
		}
	}
}

// of the marked boxes, each that overlaps `box` on y and z too: a plain box
// is reported as a pair with `owner`, and a grid cell's box loses `index`
// from its cell's list
__forceinline void havok_sweep_report_ended_overlaps(c_havok_axis_sweep *sweep, long *owner, unsigned long index, long *bits,
	s_havok_sweep_box &box, s_havok_pairs *const &pairs)
{
	s_havok_sweep_overlap_pair pair;
	pair.first = owner;
	s_havok_sweep_box *group = sweep->elements.data;
	long *word = bits;
	long *end = bits + (havok_sweep_get_box_count(*sweep) >> 5) + 1;
	for (; word < end; group += 32, word++)
	{
		s_havok_sweep_box *other = group;
		unsigned long found = *word;
		while (found)
		{
			if ((found & 0xff) == 0)
			{
				other += 8;
				found >>= 8;
				continue;
			}
			if (found & 1)
			{
				unsigned long apart;
				havok_sweep_has_yz_gap(box, *other, apart);
				if (!apart)
				{
					if ((other->owner & 1) == 0)
					{
						pair.second = other->owner;
						pairs->append(pair);
					}
					else
					{
						s_havok_sweep_grid_cell *cell = (s_havok_sweep_grid_cell *)((char *)sweep->cells + (other->owner & ~1));
						cell->boxes.remove_at(havok_sweep_find_cell_member(cell, (unsigned short)index));
					}
				}
			}
			other++;
			found >>= 1;
		}
	}
}

// Adds a box to the sweep and reports a pair for every box it overlaps.
// @retail 0x2e24b0
void c_havok_axis_sweep::havok_sweep_add_box(long *owner, s_havok_sweep_bounds const *bounds, s_havok_pairs *pairs)
{
	s_havok_bounds16 box;
	havok_sweep_quantize_box(this, *bounds, box);
	int const index = elements.size;
	s_havok_sweep_box &element = elements.next_slot();
	s_havok_sweep_box *data = elements.data;
	axes[0].havok_sweep_axis_insert_interval((long)data, index, (unsigned short)box.low[0], (unsigned short)box.high[0], &element.slots[4], &element.slots[5]);
	axes[1].havok_sweep_axis_insert_interval((long)data, index, (unsigned short)box.low[1], (unsigned short)box.high[1], &element.slots[0], &element.slots[2]);
	axes[2].havok_sweep_axis_insert_interval((long)data, index, (unsigned short)box.low[2], (unsigned short)box.high[2], &element.slots[1], &element.slots[3]);
	((c_havok_sweep_index_updater *)this)->havok_sweep_shift_slots_up((s_havok_sweep_box_slots *)data, index, element.slots);
	element.owner = (long)owner;
	*owner = index;
	{
		int const count = elements.size;
		s_havok_stack_long_array overlaps((count >> 5) + 4);
		long *bits = overlaps.data;
		havok_sweep_mark_x_overlaps(this, count, box.low[0], element.slots[4], element.slots[5], bits);
		havok_sweep_report_new_overlaps(this, owner, index, bits, element, pairs);
	}
}

// takes the box's endpoints out of each axis and moves the other boxes'
// endpoint indices back
__forceinline void havok_sweep_remove_box_endpoints(c_havok_axis_sweep *sweep, s_havok_sweep_box *data, unsigned long count, s_havok_sweep_box &box)
{
	((c_havok_endpoint_array_view *)&sweep->axes[0])->remove_two(box.slots[4], box.slots[5]);
	((c_havok_endpoint_array_view *)&sweep->axes[1])->remove_two(box.slots[0], box.slots[2]);
	((c_havok_endpoint_array_view *)&sweep->axes[2])->remove_two(box.slots[1], box.slots[3]);
	((c_havok_sweep_index_updater *)sweep)->havok_sweep_shift_slots_down((s_havok_sweep_box_slots *)data, count, box.slots);
}

// takes a box out of the sweep: every box it overlaps loses its pair (or,
// for a grid cell's box, the cell loses it), its endpoints leave each axis,
// and the last box moves into its place
// @retail 0x2e29b0
void c_havok_axis_sweep::havok_sweep_remove_box(long *owner, s_havok_pairs *pairs)
{
	unsigned long const count = elements.size;
	unsigned long const index = *owner;
	s_havok_sweep_box &box = elements.data[index];
	{
		s_havok_stack_long_array overlaps(((int)count >> 5) + 4);
		long *bits = overlaps.data;
		havok_sweep_mark_x_overlaps(this, (int)count, axes[0].data[box.slots[4]].value, box.slots[4], box.slots[5], bits);
		havok_sweep_report_ended_overlaps(this, owner, index, bits, box, pairs);
	}

	havok_sweep_remove_box_endpoints(this, elements.data, count, box);

	// the last box moves into the freed place
	if (index < count - 1)
	{
		box = elements.data[count - 1];
		axes[0].data[box.slots[4]].id = (unsigned short)index;
		axes[0].data[box.slots[5]].id = (unsigned short)index;
		if ((box.owner & 1) == 0)
		{
			axes[1].data[box.slots[0]].id = (unsigned short)index;
			axes[1].data[box.slots[2]].id = (unsigned short)index;
			axes[2].data[box.slots[1]].id = (unsigned short)index;
			axes[2].data[box.slots[3]].id = (unsigned short)index;
			*(long *)box.owner = index;
		}
		else
		{
			((s_havok_sweep_grid_cell *)((char *)cells + (box.owner & ~1)))->box = (unsigned short)index;
		}
		if (cells_used && (box.owner & 1) == 0)
		{
			// the grid cells holding the moved box hold it under its new index
			unsigned short const x_low_slot = box.slots[4];
			unsigned short const shift = (unsigned short)(16 - cell_shift);
			int first = axes[0].data[x_low_slot].value >> shift;
			if (first > 0 && elements.data[cells[first - 1].box].slots[5] > x_low_slot)
			{
				first--;
			}
			int const last = (axes[0].data[box.slots[5]].value >> shift) - 1;
			for (int m = first; m <= last; m++)
			{
				unsigned short const moved = (unsigned short)(count - 1);
				s_havok_sweep_grid_cell &cell = cells[m];
				long const position = havok_sweep_find_cell_member(&cell, moved);
				cell.boxes.data[position] = (unsigned short)index;
			}
		}
	}
	elements.resize(count - 1);
}

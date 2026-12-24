// @flags /O2 /GL-
// Havok (third-party physics library): a three-axis sweep of boxes
// (havok_axis_sweep.h): moving boxes to new bounds, endpoint by endpoint
// along each axis, and listing the pairs that start and stop overlapping.
#include "havok_sweep_quantization.h"

// non-zero when the boxes are apart on x or z: a box's upper words less the
// other's lower words go negative
__forceinline unsigned long havok_sweep_has_xz_gap(s_havok_sweep_box const &box, s_havok_sweep_box const &other)
{
	short const a = box.slots[5] - other.slots[4];
	short const b = box.slots[3] - other.slots[1];
	short const c = other.slots[5] - box.slots[4];
	short const d = other.slots[3] - box.slots[1];
	return ((a | b) | (c | d)) & 0x8000;
}

// non-zero when the boxes are apart on x or y
__forceinline unsigned long havok_sweep_has_xy_gap(s_havok_sweep_box const &box, s_havok_sweep_box const &other)
{
	short const a = box.slots[2] - other.slots[0];
	short const b = box.slots[5] - other.slots[4];
	short const c = other.slots[2] - box.slots[0];
	short const d = other.slots[5] - box.slots[4];
	return ((a | b) | (c | d)) & 0x8000;
}

// whether the boxes are apart on the two axes other than `axis`
__forceinline bool havok_sweep_is_separated_elsewhere(int axis, s_havok_sweep_box const &box, s_havok_sweep_box const &other)
{
	return (axis == 0 && havok_sweep_has_yz_gap(box, other)) || (axis == 1 && havok_sweep_has_xz_gap(box, other))
		|| (axis == 2 && havok_sweep_has_xy_gap(box, other));
}

// where `value` sits in the cell's list of boxes, or -1
__forceinline long havok_sweep_cell_find_box(s_havok_sweep_grid_cell const *cell, unsigned short value)
{
	for (long position = 0; position < cell->boxes.size; position++)
	{
		if (cell->boxes.data[position] == value)
		{
			return position;
		}
	}
	return -1;
}

// a pair of the two boxes' owners appended to `pairs`
__forceinline void havok_sweep_append_owner_pair(s_havok_pairs *pairs, s_havok_sweep_box const &box, s_havok_sweep_box const &other)
{
	s_havok_sweep_overlap_pair &pair = pairs->next_slot();
	pair.first = (long *)box.owner;
	pair.second = other.owner;
}

// the boxes start overlapping: a pair, or for a grid cell's box, the box
// joins the cell's list
__forceinline void havok_sweep_begin_overlap(s_havok_sweep_grid_cell *cells, s_havok_sweep_box const &box, unsigned long index,
	s_havok_sweep_box const &other, s_havok_pairs *pairs, bool cell_mode)
{
	if (!cell_mode)
	{
		havok_sweep_append_owner_pair(pairs, box, other);
	}
	else if ((other.owner & 1) == 0)
	{
		havok_sweep_append_owner_pair(pairs, box, other);
	}
	else
	{
		((s_havok_sweep_grid_cell *)((char *)cells + (other.owner & ~1)))->boxes.append((unsigned short)index);
	}
}

// the boxes stop overlapping: a pair, or for a grid cell's box, the box
// leaves the cell's list
__forceinline void havok_sweep_end_overlap(s_havok_sweep_grid_cell *cells, s_havok_sweep_box const &box, unsigned long index,
	s_havok_sweep_box const &other, s_havok_pairs *pairs, bool cell_mode)
{
	if (!cell_mode)
	{
		havok_sweep_append_owner_pair(pairs, box, other);
	}
	else if ((other.owner & 1) == 0)
	{
		havok_sweep_append_owner_pair(pairs, box, other);
	}
	else
	{
		s_havok_sweep_grid_cell *const cell = (s_havok_sweep_grid_cell *)((char *)cells + (other.owner & ~1));
		long const found = havok_sweep_cell_find_box(cell, (unsigned short)index);
		cell->boxes.size--;
		cell->boxes.data[found] = cell->boxes.data[cell->boxes.size];
	}
}

// a box's endpoints on one axis moved to their new values: each endpoint
// passed moves one slot over, and when the box starts (or stops) overlapping
// another on this axis while the other two overlap already, the pair is
// added (or removed); on the x axis a grid cell's box instead gains (or
// loses) the box
__forceinline void havok_sweep_move_axis_interval(c_havok_axis_sweep *sweep, int axis, s_havok_sweep_box *data, s_havok_sweep_box &box,
	unsigned long index, int new_low, int new_high, bool cell_mode, s_havok_pairs *added, s_havok_pairs *removed)
{
	int const low_slot = axis == 0 ? 4 : axis == 1 ? 0 : 1;
	int const high_slot = axis == 0 ? 5 : axis == 1 ? 2 : 3;
	s_havok_sweep_axis &endpoints = sweep->axes[axis];
	// the lower end moves down
	{
		int position = box.slots[low_slot];
		s_havok_sweep_endpoint *endpoint = endpoints.data + position;
		int value;
		while (new_low < (value = endpoint[-1].value))
		{
			int const other_id = endpoint[-1].id;
			s_havok_sweep_box &other = data[other_id];
			endpoint->value = (unsigned short)value;
			endpoint->id = other_id;
			if (value & 1)
			{
				other.slots[high_slot] = (unsigned short)position;
				if (!havok_sweep_is_separated_elsewhere(axis, box, other))
				{
					havok_sweep_begin_overlap(sweep->cells, box, index, other, added, cell_mode);
				}
			}
			else
			{
				other.slots[low_slot] = (unsigned short)position;
			}
			endpoint--;
			position--;
			endpoint->id = (unsigned short)index;
			box.slots[low_slot] = (unsigned short)position;
		}
		endpoint->value = (unsigned short)new_low;
	}
	// the upper end moves up
	{
		s_havok_sweep_endpoint *endpoint = endpoints.data + box.slots[high_slot];
		int value;
		while (new_high > (value = endpoint[1].value))
		{
			endpoint++;
			box.slots[high_slot]++;
			s_havok_sweep_box &other = data[endpoint->id];
			endpoint[-1] = endpoint[0];
			endpoint->id = (unsigned short)index;
			if ((value & 1) == 0)
			{
				other.slots[low_slot]--;
				if (!havok_sweep_is_separated_elsewhere(axis, box, other))
				{
					havok_sweep_begin_overlap(sweep->cells, box, index, other, added, cell_mode);
				}
			}
			else
			{
				other.slots[high_slot]--;
			}
		}
	}
	// the upper end moves down
	{
		s_havok_sweep_endpoint *endpoint = endpoints.data + box.slots[high_slot];
		int value;
		while (new_high < (value = endpoint[-1].value))
		{
			endpoint--;
			box.slots[high_slot]--;
			s_havok_sweep_box &other = data[endpoint->id];
			endpoint[1] = endpoint[0];
			endpoint->id = (unsigned short)index;
			if ((value & 1) == 0)
			{
				other.slots[low_slot]++;
				if (!havok_sweep_is_separated_elsewhere(axis, box, other))
				{
					havok_sweep_end_overlap(sweep->cells, box, index, other, removed, cell_mode);
				}
			}
			else
			{
				other.slots[high_slot]++;
			}
		}
		endpoint->value = (unsigned short)new_high;
	}
	// the lower end moves up
	{
		s_havok_sweep_endpoint *endpoint = endpoints.data + box.slots[low_slot];
		int value;
		while (new_low > (value = endpoint[1].value))
		{
			endpoint++;
			box.slots[low_slot]++;
			s_havok_sweep_box &other = data[endpoint->id];
			endpoint[-1] = endpoint[0];
			endpoint->id = (unsigned short)index;
			if (value & 1)
			{
				other.slots[high_slot]--;
				if (!havok_sweep_is_separated_elsewhere(axis, box, other))
				{
					havok_sweep_end_overlap(sweep->cells, box, index, other, removed, cell_mode);
				}
			}
			else
			{
				other.slots[low_slot]--;
			}
		}
		endpoint->value = (unsigned short)new_low;
	}
}

// both corners of a box quantized
__forceinline void havok_sweep_quantize_moved_box(c_havok_axis_sweep const *sweep, s_havok_sweep_bounds const &box, s_havok_bounds16 &out)
{
	s_havok_quantized_corner lower;
	s_havok_quantized_corner upper;
	havok_sweep_quantize_corner(box.lower, sweep->lower_offset, sweep->scale,
		*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_box_ceiling, lower);
	havok_sweep_quantize_corner(box.upper, sweep->upper_offset, sweep->scale,
		*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_box_ceiling, upper);
	out.low[0] = lower.words[0] & 0xfffe;
	out.low[1] = lower.words[1] & 0xfffe;
	out.low[2] = lower.words[2] & 0xfffe;
	out.high[0] = upper.words[0] | 1;
	out.high[1] = upper.words[1] | 1;
	out.high[2] = upper.words[2] | 1;
}

// one box moved to its quantized bounds along x (where grid cells' boxes
// gain or lose it), then y, then z
__forceinline void havok_sweep_move_box(c_havok_axis_sweep *sweep, long *owner, s_havok_bounds16 const &bounds,
	s_havok_pairs *added, s_havok_pairs *removed)
{
	s_havok_sweep_box *data = sweep->elements.data;
	unsigned long index = *owner;
	s_havok_sweep_box &box = data[index];
	havok_sweep_move_axis_interval(sweep, 0, data, box, index, bounds.low[0], bounds.high[0], true, added, removed);
	havok_sweep_move_axis_interval(sweep, 1, data, box, index, bounds.low[1], bounds.high[1], false, added, removed);
	havok_sweep_move_axis_interval(sweep, 2, data, box, index, bounds.low[2], bounds.high[2], false, added, removed);
}

// Moves boxes to new bounds along each axis and lists the pairs that start and stop overlapping.
// @retail 0x2e0350
void c_havok_axis_sweep::havok_sweep_move_boxes(long *const *owners, s_havok_sweep_bounds const *bounds, long count, s_havok_pairs *added, s_havok_pairs *removed)
{
	long *const *end = owners + count;
	for (long *const *owner = owners; owner < end; owner++)
	{
		s_havok_bounds16 box;
		havok_sweep_quantize_moved_box(this, *bounds, box);
		havok_sweep_move_box(this, *owner, box, added, removed);
		bounds++;
	}
}

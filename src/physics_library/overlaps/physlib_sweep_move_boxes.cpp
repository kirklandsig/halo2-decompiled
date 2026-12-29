// @flags /O2 /GL-
// The sweep moves boxes by sliding their endpoints through three sorted lists.
// A slot is an endpoint's position in its list. Each box stores its six slots.
// Start with physlib_sweep_move_boxes at the end. physlib_sweep_move_axis_interval moves
// the ends outward and then inward on one axis. Crossings change which pairs overlap
// and which grid cells list each box. Each cell marks a boundary on x and lists the boxes that span it.
#include "physlib_sweep_quantization.h"

enum { k_physlib_sweep_slot_sign_bit = 0x8000 };

// Returns zero if the boxes overlap on both x and z, or the sign bit if either axis has a gap.
// A negative difference between an upper slot and the opposite lower slot signals a gap.
// The sign bit combines the tests in both directions on both axes.
__forceinline unsigned long physlib_sweep_has_xz_gap(s_physlib_sweep_box const &box, s_physlib_sweep_box const &other)
{
	short const a = box.slots[_physlib_sweep_slot_upper_x] - other.slots[_physlib_sweep_slot_lower_x];
	short const b = box.slots[_physlib_sweep_slot_upper_z] - other.slots[_physlib_sweep_slot_lower_z];
	short const c = other.slots[_physlib_sweep_slot_upper_x] - box.slots[_physlib_sweep_slot_lower_x];
	short const d = other.slots[_physlib_sweep_slot_upper_z] - box.slots[_physlib_sweep_slot_lower_z];
	return ((a | b) | (c | d)) & k_physlib_sweep_slot_sign_bit;
}

// Returns zero if the boxes overlap on both x and y, or the sign bit if either axis has a gap.
__forceinline unsigned long physlib_sweep_has_xy_gap(s_physlib_sweep_box const &box, s_physlib_sweep_box const &other)
{
	short const a = box.slots[_physlib_sweep_slot_upper_y] - other.slots[_physlib_sweep_slot_lower_y];
	short const b = box.slots[_physlib_sweep_slot_upper_x] - other.slots[_physlib_sweep_slot_lower_x];
	short const c = other.slots[_physlib_sweep_slot_upper_y] - box.slots[_physlib_sweep_slot_lower_y];
	short const d = other.slots[_physlib_sweep_slot_upper_x] - box.slots[_physlib_sweep_slot_lower_x];
	return ((a | b) | (c | d)) & k_physlib_sweep_slot_sign_bit;
}

// Returns true if the boxes have a gap on either of the two axes other than the given one.
__forceinline bool physlib_sweep_is_separated_elsewhere(int axis, s_physlib_sweep_box const &box, s_physlib_sweep_box const &other)
{
	return (axis == 0 && physlib_sweep_has_yz_gap(box, other)) || (axis == 1 && physlib_sweep_has_xz_gap(box, other))
		|| (axis == 2 && physlib_sweep_has_xy_gap(box, other));
}

// Returns the position of the box in the cell, or -1 if the box is absent.
__forceinline long physlib_sweep_cell_find_box(s_physlib_sweep_grid_cell const *cell, unsigned short box_index)
{
	for (long position = 0; position < cell->boxes.size; position++)
	{
		if (cell->boxes.data[position] == box_index)
		{
			return position;
		}
	}
	return -1;
}

__forceinline void physlib_sweep_append_owner_pair(s_physlib_sweep_pair_array *pairs, s_physlib_sweep_box const &box, s_physlib_sweep_box const &other)
{
	s_physlib_sweep_overlap_pair &pair = pairs->next_slot();
	pair.first = (long *)box.owner;
	pair.second = other.owner;
}

// Records an overlap that begins, normally by appending the two owners to pairs.
// On the x axis, where cell_mode is true, an odd owner marks a grid cell. The cell records the box index instead
// of a pair. Without the low bit, the owner is the cell's byte offset into cells.
__forceinline void physlib_sweep_begin_overlap(s_physlib_sweep_grid_cell *cells, s_physlib_sweep_box const &box, unsigned long index,
	s_physlib_sweep_box const &other, s_physlib_sweep_pair_array *pairs, bool cell_mode)
{
	if (!cell_mode)
	{
		physlib_sweep_append_owner_pair(pairs, box, other);
	}
	else if ((other.owner & k_physlib_sweep_cell_flag) == 0)
	{
		physlib_sweep_append_owner_pair(pairs, box, other);
	}
	else
	{
		((s_physlib_sweep_grid_cell *)((char *)cells + (other.owner & ~k_physlib_sweep_cell_flag)))->boxes.append((unsigned short)index);
	}
}

// Records an overlap that ends, by appending the two owners to pairs or taking the box out of a grid cell.
// Cell membership is unordered, so the last index can fill the gap left by the departing box.
__forceinline void physlib_sweep_end_overlap(s_physlib_sweep_grid_cell *cells, s_physlib_sweep_box const &box, unsigned long index,
	s_physlib_sweep_box const &other, s_physlib_sweep_pair_array *pairs, bool cell_mode)
{
	if (!cell_mode)
	{
		physlib_sweep_append_owner_pair(pairs, box, other);
	}
	else if ((other.owner & k_physlib_sweep_cell_flag) == 0)
	{
		physlib_sweep_append_owner_pair(pairs, box, other);
	}
	else
	{
		s_physlib_sweep_grid_cell *const cell = (s_physlib_sweep_grid_cell *)((char *)cells + (other.owner & ~k_physlib_sweep_cell_flag));
		long const found = physlib_sweep_cell_find_box(cell, (unsigned short)index);
		cell->boxes.size--;
		cell->boxes.data[found] = cell->boxes.data[cell->boxes.size];
	}
}

// Moves the two ends of a box to new_low and new_high on one axis and records the overlaps that change.
// Moves each crossed endpoint one slot to keep the axis sorted. Crossing an opposite endpoint
// changes a pair only if the boxes overlap on both other axes.
__forceinline void physlib_sweep_move_axis_interval(c_physlib_axis_sweep *sweep, int axis, s_physlib_sweep_box *data, s_physlib_sweep_box &box,
	unsigned long index, int new_low, int new_high, bool cell_mode, s_physlib_sweep_pair_array *added, s_physlib_sweep_pair_array *removed)
{
	int const low_slot = axis == 0 ? _physlib_sweep_slot_lower_x : axis == 1 ? _physlib_sweep_slot_lower_y : _physlib_sweep_slot_lower_z;
	int const high_slot = axis == 0 ? _physlib_sweep_slot_upper_x : axis == 1 ? _physlib_sweep_slot_upper_y : _physlib_sweep_slot_upper_z;
	s_physlib_sweep_axis &endpoints = sweep->axes[axis];

	// Move the ends outward before moving either inward so they never cross each other.
	{
		int position = box.slots[low_slot];
		s_physlib_sweep_endpoint *endpoint = endpoints.data + position;
		int value;
		while (new_low < (value = endpoint[-1].value))
		{
			int const other_id = endpoint[-1].id;
			s_physlib_sweep_box &other = data[other_id];
			endpoint->value = (unsigned short)value;
			endpoint->id = other_id;
			if (value & k_physlib_sweep_upper_flag)
			{
				other.slots[high_slot] = (unsigned short)position;
				if (!physlib_sweep_is_separated_elsewhere(axis, box, other))
				{
					physlib_sweep_begin_overlap(sweep->cells, box, index, other, added, cell_mode);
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

	// The upper end can also open overlaps as it moves right.
	{
		s_physlib_sweep_endpoint *endpoint = endpoints.data + box.slots[high_slot];
		int value;
		while (new_high > (value = endpoint[1].value))
		{
			endpoint++;
			box.slots[high_slot]++;
			s_physlib_sweep_box &other = data[endpoint->id];
			endpoint[-1] = endpoint[0];
			endpoint->id = (unsigned short)index;
			if ((value & k_physlib_sweep_upper_flag) == 0)
			{
				other.slots[low_slot]--;
				if (!physlib_sweep_is_separated_elsewhere(axis, box, other))
				{
					physlib_sweep_begin_overlap(sweep->cells, box, index, other, added, cell_mode);
				}
			}
			else
			{
				other.slots[high_slot]--;
			}
		}
	}

	// The inward passes can end overlaps opened by the outward passes above.
	{
		s_physlib_sweep_endpoint *endpoint = endpoints.data + box.slots[high_slot];
		int value;
		while (new_high < (value = endpoint[-1].value))
		{
			endpoint--;
			box.slots[high_slot]--;
			s_physlib_sweep_box &other = data[endpoint->id];
			endpoint[1] = endpoint[0];
			endpoint->id = (unsigned short)index;
			if ((value & k_physlib_sweep_upper_flag) == 0)
			{
				other.slots[low_slot]++;
				if (!physlib_sweep_is_separated_elsewhere(axis, box, other))
				{
					physlib_sweep_end_overlap(sweep->cells, box, index, other, removed, cell_mode);
				}
			}
			else
			{
				other.slots[high_slot]++;
			}
		}
		endpoint->value = (unsigned short)new_high;
	}

	// The lower end leaves intervals behind as it moves right.
	{
		s_physlib_sweep_endpoint *endpoint = endpoints.data + box.slots[low_slot];
		int value;
		while (new_low > (value = endpoint[1].value))
		{
			endpoint++;
			box.slots[low_slot]++;
			s_physlib_sweep_box &other = data[endpoint->id];
			endpoint[-1] = endpoint[0];
			endpoint->id = (unsigned short)index;
			if (value & k_physlib_sweep_upper_flag)
			{
				other.slots[high_slot]--;
				if (!physlib_sweep_is_separated_elsewhere(axis, box, other))
				{
					physlib_sweep_end_overlap(sweep->cells, box, index, other, removed, cell_mode);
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

// Converts the new bounds to endpoint coordinates. Even values mark lower endpoints and odd values mark
// upper endpoints.
__forceinline void physlib_sweep_quantize_moved_box(c_physlib_axis_sweep const *sweep, s_physlib_bounds const &box, s_physlib_bounds16 &out)
{
	s_physlib_quantized_corner lower;
	s_physlib_quantized_corner upper;
	physlib_sweep_quantize_corner(box.lower, sweep->lower_offset, sweep->scale,
		*(__m128 const *)g_physlib_sweep_coordinate_floor, *(__m128 const *)g_physlib_sweep_box_ceiling, lower);
	physlib_sweep_quantize_corner(box.upper, sweep->upper_offset, sweep->scale,
		*(__m128 const *)g_physlib_sweep_coordinate_floor, *(__m128 const *)g_physlib_sweep_box_ceiling, upper);
	out.low[0] = lower.words[0] & k_physlib_sweep_lower_mask;
	out.low[1] = lower.words[1] & k_physlib_sweep_lower_mask;
	out.low[2] = lower.words[2] & k_physlib_sweep_lower_mask;
	out.high[0] = upper.words[0] | k_physlib_sweep_upper_flag;
	out.high[1] = upper.words[1] | k_physlib_sweep_upper_flag;
	out.high[2] = upper.words[2] | k_physlib_sweep_upper_flag;
}

// Moves one owner's box on all three axes and records the overlaps that begin or end.
// Only the x axis has grid cell endpoints.
__forceinline void physlib_sweep_move_box(c_physlib_axis_sweep *sweep, long *owner, s_physlib_bounds16 const &bounds,
	s_physlib_sweep_pair_array *added, s_physlib_sweep_pair_array *removed)
{
	s_physlib_sweep_box *data = sweep->elements.data;
	unsigned long index = *owner;
	s_physlib_sweep_box &box = data[index];
	physlib_sweep_move_axis_interval(sweep, 0, data, box, index, bounds.low[0], bounds.high[0], true, added, removed);
	physlib_sweep_move_axis_interval(sweep, 1, data, box, index, bounds.low[1], bounds.high[1], false, added, removed);
	physlib_sweep_move_axis_interval(sweep, 2, data, box, index, bounds.low[2], bounds.high[2], false, added, removed);
}

// Moves count boxes, one for each owner, to new world bounds. Appends the overlaps that begin to added and
// those that end to removed. The boxes move in the supplied order. A pair can appear in both lists as the
// endpoints move. The broad phase dispatcher skips such pairs after the caller sorts both lists with
// physlib_broadphase_prepare_pair_list.
// @retail 0x2e0350
void c_physlib_axis_sweep::physlib_sweep_move_boxes(long *const *owners, s_physlib_bounds const *bounds, long count, s_physlib_sweep_pair_array *added, s_physlib_sweep_pair_array *removed)
{
	long *const *end = owners + count;
	for (long *const *owner = owners; owner < end; owner++)
	{
		s_physlib_bounds16 box;
		physlib_sweep_quantize_moved_box(this, *bounds, box);
		physlib_sweep_move_box(this, *owner, box, added, removed);
		bounds++;
	}
}

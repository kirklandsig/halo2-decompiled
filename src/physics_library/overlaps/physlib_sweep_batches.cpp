// @flags /O2 /GL- /GX
// The sweep updates each axis for a whole batch of boxes at a time.
// It updates owner indices and grid cell lists as boxes enter or leave the sweep.

#include "physlib_sweep_index_arrays.h"
#include "physlib_sweep_batches.h"
#include "physlib_sweep_search.h"

// Return the start of the added elements. If they do not fit, at least double the capacity.
__forceinline void *physlib_sweep_batch_grow_array(void *array, long count, long element_size)
{
	s_physlib_growable_array *header = (s_physlib_growable_array *)array;
	long const old_size = header->size;
	long const new_size = old_size + count;
	long capacity = header->capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < new_size)
	{
		capacity *= 2;
		physlib_array_set_capacity(array, new_size >= capacity ? new_size : capacity, element_size);
	}
	header->size = new_size;
	return (char *)header->data + old_size * element_size;
}

// Inserts a batch of boxes and appends the new overlaps to pairs. Each owner supplies one box at the
// same position in the bounds array. Only the new endpoints on each axis are sorted. They are merged
// with the old ones before the search for new overlaps.
// @retail 0x2e50d0
void c_physlib_sweep_batches::physlib_sweep_add_box_batch(s_physlib_sweep_owner_array const *owners, s_physlib_aabbs const *bounds, s_physlib_sweep_pair_array *pairs)
{
	int const bounds_count = bounds->size;
	if (bounds_count < 1)
	{
		return;
	}
	int const first_index = elements.size;
	int const count = owners->size;
	physlib_sweep_batch_grow_array(&elements, count, sizeof(s_physlib_sweep_box));
	{
		int old_sizes[3];
		old_sizes[0] = axes[0].size;
		old_sizes[1] = axes[1].size;
		old_sizes[2] = axes[2].size;
		s_physlib_sweep_endpoint *room[3];
		room[0] = (s_physlib_sweep_endpoint *)physlib_sweep_batch_grow_array(&axes[0], count * 2, sizeof(s_physlib_sweep_endpoint));
		room[1] = (s_physlib_sweep_endpoint *)physlib_sweep_batch_grow_array(&axes[1], count * 2, sizeof(s_physlib_sweep_endpoint));
		room[2] = (s_physlib_sweep_endpoint *)physlib_sweep_batch_grow_array(&axes[2], count * 2, sizeof(s_physlib_sweep_endpoint));
		// Each owner gets the index shared by its six endpoints.
		for (int i = 0; i < count; i++)
		{
			s_physlib_bounds16 box;
			physlib_sweep_quantize_box(this, bounds->data[i], box);
			int const index = first_index + i;
			s_physlib_sweep_box &element = elements.data[index];
			long *owner = owners->data[i];
			element.owner = (long)owner;
			*owner = index;
			room[0][i * 2].value = (unsigned short)box.low[0];
			room[0][i * 2].id = (unsigned short)index;
			room[0][i * 2 + 1].value = (unsigned short)box.high[0];
			room[0][i * 2 + 1].id = (unsigned short)index;
			room[1][i * 2].value = (unsigned short)box.low[1];
			room[1][i * 2].id = (unsigned short)index;
			room[1][i * 2 + 1].value = (unsigned short)box.high[1];
			room[1][i * 2 + 1].id = (unsigned short)index;
			room[2][i * 2].value = (unsigned short)box.low[2];
			room[2][i * 2].id = (unsigned short)index;
			room[2][i * 2 + 1].value = (unsigned short)box.high[2];
			room[2][i * 2 + 1].id = (unsigned short)index;
		}
		// The old endpoints already lie in order on each axis.
		s_physlib_sweep_box *data = elements.data;
		for (int a = 0; a < 3; a++)
		{
			physlib_sweep_sort_batch_endpoints((s_physlib_sweep_sort_entry *)room[a], count * 2);
		}
		for (int a = 0; a < 3; a++)
		{
			((c_physlib_sweep_axis_editor *)&axes[a])->physlib_sweep_axis_merge_runs((char *)data, old_sizes[a], count * 2, a);
		}
		if (boundary_count)
		{
			int const added = count * 2;
			for (int k = 0; k < boundary_count; k++)
			{
				s_physlib_sweep_grid_cell const &cell = cells[k];
				s_physlib_sweep_box &cell_box = elements.data[cell.box];
				// Cells share the y and z sentinels, so the merge never updates their upper slots.
				cell_box.slots[_physlib_sweep_slot_upper_y] += added;
				cell_box.slots[_physlib_sweep_slot_upper_z] += added;
			}
		}
	}
	{
		// The search for new overlaps starts at each lower x endpoint. Its last argument, 1, asks for overlaps that begin.
		s_physlib_stack_long_array lower_ends(count);
		lower_ends.size = count;
		for (int i = 0; i < count; i++)
		{
			((s_physlib_sweep_endpoint *)lower_ends.data)[i].id = (unsigned short)(first_index + i);
			((s_physlib_sweep_endpoint *)lower_ends.data)[i].value = elements.data[first_index + i].slots[_physlib_sweep_slot_lower_x];
		}
		physlib_sweep_report_batch_pairs((s_physlib_sweep_endpoint *)lower_ends.data, count, pairs, 1);
	}
}

// Removes a batch of boxes from the sweep and reports lost overlaps before the slots change.
// The batch must contain at least one box because each axis reads its first removed slot.
// Boxes from the end fill the gaps. The index map updates the axes and grid cell lists.
// @retail 0x2e5590
void c_physlib_sweep_batches::physlib_sweep_remove_box_batch(s_physlib_sweep_owner_array const *owners, s_physlib_sweep_pair_array *pairs)
{
	int const count = owners->size;
	int box_count = elements.size;
	{
		// The old x positions still identify the pairs that separate. The last argument, 0, asks for overlaps that end.
		s_physlib_stack_long_array lower_ends(count);
		lower_ends.size = count;
		if (0 < count)
		{
			for (int i = 0; i < count; i++)
			{
				long *owner = owners->data[i];
				((s_physlib_sweep_endpoint *)lower_ends.data)[i].id = (unsigned short)*owner;
				((s_physlib_sweep_endpoint *)lower_ends.data)[i].value = elements.data[*owner].slots[_physlib_sweep_slot_lower_x];
			}
		}
		physlib_sweep_report_batch_pairs((s_physlib_sweep_endpoint *)lower_ends.data, count, pairs, 0);
	}
	// Each axis loses two endpoints per departing box.
	int const removed = count * 2;
	s_physlib_sweep_index_stack x_slots(removed);
	s_physlib_sweep_index_stack y_slots(removed);
	s_physlib_sweep_index_stack z_slots(removed);
	x_slots.size = removed;
	y_slots.size = removed;
	z_slots.size = removed;
	// The address of this local marks every hole while the last boxes move into place.
	long removed_owner = 0;
	{
		for (int i = 0, j = 0; i < count; i++, j += 2)
		{
			int const index = *owners->data[i];
			s_physlib_sweep_box &box = elements.data[index];
			x_slots.data[j] = box.slots[_physlib_sweep_slot_lower_x];
			x_slots.data[j + 1] = box.slots[_physlib_sweep_slot_upper_x];
			y_slots.data[j] = box.slots[_physlib_sweep_slot_lower_y];
			y_slots.data[j + 1] = box.slots[_physlib_sweep_slot_upper_y];
			z_slots.data[j] = box.slots[_physlib_sweep_slot_lower_z];
			z_slots.data[j + 1] = box.slots[_physlib_sweep_slot_upper_z];
			box.owner = (long)&removed_owner;
			*owners->data[i] = 0;
		}
	}
	// The last surviving boxes fill the gaps left by removals.
	s_physlib_sweep_index_stack new_index(box_count);
	new_index.size = box_count;
	{
		int last = box_count - 1;
		for (int i = 0; i <= last;)
		{
			if (elements.data[last].owner == (long)&removed_owner)
			{
				last--;
				continue;
			}
			s_physlib_sweep_box &box = elements.data[i];
			if (box.owner == (long)&removed_owner)
			{
				box = elements.data[last];
				new_index.data[last] = (unsigned short)i;
				// An odd owner marks a grid cell. Without the low bit it is the byte offset into cells.
				long const owner = box.owner;
				if ((owner & k_physlib_sweep_cell_flag) == 0)
				{
					*(long *)owner = i;
				}
				else
				{
					s_physlib_sweep_grid_cell *cell = (s_physlib_sweep_grid_cell *)((char *)cells + (owner & ~k_physlib_sweep_cell_flag));
					cell->box = (unsigned short)i;
				}
				last--;
			}
			else
			{
				new_index.data[i] = (unsigned short)i;
				i++;
			}
		}
		box_count = last + 1;
	}
	elements.resize(box_count);

	// The remaining endpoints take their boxes' new indices.
	((c_physlib_sweep_axis_editor *)&axes[0])->physlib_sweep_axis_remove_slots(
		(char *)elements.data, (s_physlib_removed_slots *)&x_slots, 0, (s_physlib_box_renumbering const *)&new_index);
	((c_physlib_sweep_axis_editor *)&axes[1])->physlib_sweep_axis_remove_slots(
		(char *)elements.data, (s_physlib_removed_slots *)&y_slots, 1, (s_physlib_box_renumbering const *)&new_index);
	((c_physlib_sweep_axis_editor *)&axes[2])->physlib_sweep_axis_remove_slots(
		(char *)elements.data, (s_physlib_removed_slots *)&z_slots, 2, (s_physlib_box_renumbering const *)&new_index);

	// Grid cells also keep box indices in their overlap lists.
	if (boundary_count)
	{
		for (int k = 0; k < boundary_count; k++)
		{
			s_physlib_sweep_grid_cell &cell = cells[k];
			s_physlib_sweep_box &cell_box = elements.data[cell.box];
			cell_box.slots[_physlib_sweep_slot_upper_y] -= removed;
			cell_box.slots[_physlib_sweep_slot_upper_z] -= removed;
			for (int i = 0; i < cell.boxes.size; i++)
			{
				unsigned short *data = cell.boxes.data + i;
				unsigned short const old_index = *data;
				*data = new_index.data[old_index];
			}
		}
	}
}

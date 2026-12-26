// @flags /O2 /GL- /GX
// The sweep updates each axis for a whole batch of boxes at a time.
// It updates owner indices and grid cell lists as boxes enter or leave the sweep.

#include "sweep_short_storage.h"
#include "havok_sweep_batches.h"
#include "havok_sweep_search.h"

// The axis editor removes both endpoint slots of every departing box.
struct s_havok_removed_slots
{
	unsigned short *indices;
	long count;
};

// The table maps old box indices to their positions after compaction.
struct s_havok_box_renumbering
{
	unsigned short *new_index;
};

struct s_havok_axis_endpoint;

class c_havok_sweep_axis_editor
{
public:
	s_havok_axis_endpoint *endpoints;
	long size;
	unsigned long capacity_and_flags;

	void havok_sweep_axis_merge_runs(char *objects, long first_count, long second_count, long axis);
	void havok_sweep_axis_remove_slots(char *objects, s_havok_removed_slots *removed, long axis, s_havok_box_renumbering const *renumbering);
};

// Return the start of the added elements. If they do not fit, at least double the capacity.
__forceinline void *havok_sweep_batch_grow_array(void *array, long count, long element_size)
{
	s_havok_growable_array *header = (s_havok_growable_array *)array;
	long const old_size = header->size;
	long const new_size = old_size + count;
	long capacity = header->capacity_and_flags & 0x7fffffff;
	if (capacity < new_size)
	{
		capacity *= 2;
		havok_array_set_capacity(array, new_size >= capacity ? new_size : capacity, element_size);
	}
	header->size = new_size;
	return (char *)header->data + old_size * element_size;
}

// Each owner supplies one box in the matching position in the bounds array. Sort only
// the new endpoints on each axis and merge them before looking for new overlaps.
// @retail 0x2e50d0
void c_havok_sweep_batches::havok_sweep_add_box_batch(s_havok_sweep_owner_array const *owners, s_havok_aabbs const *bounds, s_havok_sweep_pair_array *pairs)
{
	int const bounds_count = bounds->size;
	if (bounds_count < 1)
	{
		return;
	}
	int const first_index = elements.size;
	int const count = owners->size;
	havok_sweep_batch_grow_array(&elements, count, sizeof(s_havok_sweep_box));
	{
		int old_sizes[3];
		old_sizes[0] = axes[0].size;
		old_sizes[1] = axes[1].size;
		old_sizes[2] = axes[2].size;
		s_havok_sweep_endpoint *room[3];
		room[0] = (s_havok_sweep_endpoint *)havok_sweep_batch_grow_array(&axes[0], count * 2, sizeof(s_havok_sweep_endpoint));
		room[1] = (s_havok_sweep_endpoint *)havok_sweep_batch_grow_array(&axes[1], count * 2, sizeof(s_havok_sweep_endpoint));
		room[2] = (s_havok_sweep_endpoint *)havok_sweep_batch_grow_array(&axes[2], count * 2, sizeof(s_havok_sweep_endpoint));
		for (int i = 0; i < count; i++)
		{
			s_havok_bounds16 box;
			havok_sweep_quantize_box(this, bounds->data[i], box);
			int const index = first_index + i;
			s_havok_sweep_box &element = elements.data[index];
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
		s_havok_sweep_box *data = elements.data;
		for (int a = 0; a < 3; a++)
		{
			havok_sweep_sort_batch_endpoints((s_havok_sort_entry *)room[a], count * 2);
		}
		for (int a = 0; a < 3; a++)
		{
			((c_havok_sweep_axis_editor *)&axes[a])->havok_sweep_axis_merge_runs((char *)data, old_sizes[a], count * 2, a);
		}
		if (boundary_count)
		{
			int const added = count * 2;
			for (int k = 0; k < boundary_count; k++)
			{
				s_havok_sweep_grid_cell const &cell = cells[k];
				s_havok_sweep_box &cell_box = elements.data[cell.box];
				// Cells share the y and z sentinels, so the merge never updates their upper slots.
				cell_box.slots[2] += added;
				cell_box.slots[3] += added;
			}
		}
	}
	{
		s_havok_stack_long_array lower_ends(count);
		lower_ends.size = count;
		for (int i = 0; i < count; i++)
		{
			((s_havok_sweep_endpoint *)lower_ends.data)[i].id = (unsigned short)(first_index + i);
			((s_havok_sweep_endpoint *)lower_ends.data)[i].value = elements.data[first_index + i].slots[4];
		}
		havok_sweep_report_batch_pairs((s_havok_sweep_endpoint *)lower_ends.data, count, pairs, 1);
	}
}

// The batch must contain at least one box because each axis reads its first removed slot.
// Report lost overlaps while the old slots are still valid. Fill gaps with boxes from
// the end, then use the index map to update the axes and grid cell lists.
// @retail 0x2e5590
void c_havok_sweep_batches::havok_sweep_remove_box_batch(s_havok_sweep_owner_array const *owners, s_havok_sweep_pair_array *pairs)
{
	int const count = owners->size;
	int box_count = elements.size;
	{
		s_havok_stack_long_array lower_ends(count);
		lower_ends.size = count;
		if (0 < count)
		{
			for (int i = 0; i < count; i++)
			{
				long *owner = owners->data[i];
				((s_havok_sweep_endpoint *)lower_ends.data)[i].id = *(unsigned short *)owner;
				((s_havok_sweep_endpoint *)lower_ends.data)[i].value = elements.data[*owner].slots[4];
			}
		}
		havok_sweep_report_batch_pairs((s_havok_sweep_endpoint *)lower_ends.data, count, pairs, 0);
	}
	int const removed = count * 2;
	s_havok_sweep_index_stack x_slots(removed);
	s_havok_sweep_index_stack y_slots(removed);
	s_havok_sweep_index_stack z_slots(removed);
	x_slots.size = removed;
	y_slots.size = removed;
	z_slots.size = removed;
	// The address of this local marks every hole while the last boxes move into place.
	long removed_owner = 0;
	{
		for (int i = 0, j = 0; i < count; i++, j += 2)
		{
			int const index = *owners->data[i];
			s_havok_sweep_box &box = elements.data[index];
			x_slots.data[j] = box.slots[4];
			x_slots.data[j + 1] = box.slots[5];
			y_slots.data[j] = box.slots[0];
			y_slots.data[j + 1] = box.slots[2];
			z_slots.data[j] = box.slots[1];
			z_slots.data[j + 1] = box.slots[3];
			box.owner = (long)&removed_owner;
			*owners->data[i] = 0;
		}
	}
	s_havok_sweep_index_stack new_index(box_count);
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
			s_havok_sweep_box &box = elements.data[i];
			if (box.owner == (long)&removed_owner)
			{
				box = elements.data[last];
				new_index.data[last] = (unsigned short)i;
				long const owner = box.owner;
				if ((owner & 1) == 0)
				{
					*(long *)owner = i;
				}
				else
				{
					s_havok_sweep_grid_cell *cell = (s_havok_sweep_grid_cell *)((char *)cells + (owner & ~1));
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

	((c_havok_sweep_axis_editor *)&axes[0])->havok_sweep_axis_remove_slots(
		(char *)elements.data, (s_havok_removed_slots *)&x_slots, 0, (s_havok_box_renumbering const *)&new_index);
	((c_havok_sweep_axis_editor *)&axes[1])->havok_sweep_axis_remove_slots(
		(char *)elements.data, (s_havok_removed_slots *)&y_slots, 1, (s_havok_box_renumbering const *)&new_index);
	((c_havok_sweep_axis_editor *)&axes[2])->havok_sweep_axis_remove_slots(
		(char *)elements.data, (s_havok_removed_slots *)&z_slots, 2, (s_havok_box_renumbering const *)&new_index);

	if (boundary_count)
	{
		for (int k = 0; k < boundary_count; k++)
		{
			s_havok_sweep_grid_cell &cell = cells[k];
			s_havok_sweep_box &cell_box = elements.data[cell.box];
			cell_box.slots[2] -= removed;
			cell_box.slots[3] -= removed;
			for (int i = 0; i < cell.boxes.size; i++)
			{
				unsigned short *data = cell.boxes.data + i;
				unsigned short const old_index = *data;
				*data = new_index.data[old_index];
			}
		}
	}
}

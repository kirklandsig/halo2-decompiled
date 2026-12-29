// @flags /O2 /GL-
// The sweep can supply world bounds for every box in element order or for one box by owner.

#include "physlib_sweep_search.h"

// Replaces out with the world bounds of every box in element order.
// This includes the sentinel box at index zero and every grid cell box.
// @retail 0x2e1020
void c_physlib_axis_sweep::physlib_sweep_get_all_bounds(s_physlib_aabbs *out)
{
	if ((out->capacity_and_flags & k_physlib_array_capacity_mask) < elements.size)
	{
		physlib_array_set_capacity(out, elements.size, sizeof(s_physlib_bounds));
	}
	out->size = elements.size;
	for (int i = 0; i < elements.size; i++)
	{
		physlib_sweep_get_box_bounds(&elements.data[i], &out->data[i]);
	}
}

// Writes the world bounds of the owner's box to bounds.
// The owner stores the current index, and the parameter index points to it. The index can change when
// one box or a batch is removed, and when physlib_sweep_reorder_boxes sorts the boxes.
// @retail 0x2e1090
void c_physlib_axis_sweep::physlib_sweep_get_owner_bounds(long const *index, s_physlib_bounds *bounds)
{
	physlib_sweep_get_box_bounds(&elements.data[*index], bounds);
}

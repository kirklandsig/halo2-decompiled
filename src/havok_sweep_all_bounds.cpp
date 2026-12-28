// @flags /O2 /GL-
// The sweep can supply world bounds for every box in element order or for one box by owner.

#include "havok_sweep_search.h"

// Replaces out with the world bounds of every box in element order.
// This includes the sentinel box at index zero and every grid cell box.
// @retail 0x2e1020
void c_havok_axis_sweep::havok_sweep_get_all_bounds(s_havok_aabbs *out)
{
	if ((out->capacity_and_flags & k_havok_array_capacity_mask) < elements.size)
	{
		havok_array_set_capacity(out, elements.size, sizeof(s_havok_bounds));
	}
	out->size = elements.size;
	for (int i = 0; i < elements.size; i++)
	{
		havok_sweep_get_box_bounds(&elements.data[i], &out->data[i]);
	}
}

// Writes the world bounds of the owner's box to bounds.
// The owner stores the current index, and the parameter index points to it. The index can change when
// one box or a batch is removed, and when havok_sweep_reorder_boxes sorts the boxes.
// @retail 0x2e1090
void c_havok_axis_sweep::havok_sweep_get_owner_bounds(long const *index, s_havok_bounds *bounds)
{
	havok_sweep_get_box_bounds(&elements.data[*index], bounds);
}

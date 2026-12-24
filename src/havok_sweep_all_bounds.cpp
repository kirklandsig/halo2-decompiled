// @flags /O2 /GL-
// Havok (third-party physics library): a three-axis sweep of boxes
// (axis_sweep_2e1090.h): the boxes of all of them into an array and the box
// of one picked by an index the caller points to.
#include "sweep_search_2e1090.h"

// the boxes of all the elements, in order
// @retail 0x2e1020
void c_havok_axis_sweep::havok_sweep_get_all_bounds(bounds_array_2e1020 *out)
{
	if ((out->capacity_and_flags & 0x7fffffff) < elements.size)
	{
		havok_array_set_capacity(out, elements.size, sizeof(s_havok_sweep_bounds));
	}
	out->size = elements.size;
	for (int i = 0; i < elements.size; i++)
	{
		havok_sweep_get_box_bounds(&elements.data[i], &out->data[i]);
	}
}

// Gives the world bounds of the box whose index the owner holds.
// @retail 0x2e1090
void c_havok_axis_sweep::havok_sweep_get_owner_bounds(long const *index, s_havok_sweep_bounds *bounds)
{
	havok_sweep_get_box_bounds(&elements.data[*index], bounds);
}

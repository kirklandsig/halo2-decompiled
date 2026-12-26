// @flags /O2 /GL-
// Shape lists use consecutive child indices as keys and return -1 after the last child.
// Even an empty list starts at key zero.
// The second word of each entry holds the child's collision filter.

#include "shape_child_list.h"

// @retail 0x2fc1b0
int c_havok_shape_list::next(int index) const
{
	index++;
	if (index >= count)
	{
		index = NONE;
	}
	return index;
}

// @retail 0x2fc1e0
long c_havok_shape_list::child_collision_filter_key(long index) const
{
	return entries[index].collision_filter;
}

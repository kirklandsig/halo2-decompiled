// @flags /O2 /GL-
// Havok (third-party physics library): stepping through a list (-1 after
// the last) and reading an entry's second word.

#include "shape_child_list.h"

// @retail 0x2fc1b0
int c_havok_shape_list::next(int index) const
{
	index++;
	if (index >= count)
	{
		index = -1;
	}
	return index;
}

// @retail 0x2fc1e0
long c_havok_shape_list::slot_14(long index) const
{
	return entries[index].collision_filter;
}

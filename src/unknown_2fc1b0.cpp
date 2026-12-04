// @flags /O2 /GL-
// Havok (third-party physics library): stepping through a list (-1 after
// the last) and reading an entry's second word.

#include "shape_child_list.h"

// @retail 0x2fc1b0
int list_shape_2fc120::next(int index) const
{
	index++;
	if (index >= count)
	{
		index = -1;
	}
	return index;
}

// @retail 0x2fc1e0
long list_shape_2fc120::slot_14(long index) const
{
	return entries[index].field_4;
}

dword list_shape_2fc120::next_key(dword index) const
{
	return next(static_cast<int>(index));
}

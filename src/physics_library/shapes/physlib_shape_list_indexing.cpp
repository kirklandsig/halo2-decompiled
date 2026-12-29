// @flags /O2 /GL-
// A shape list uses the child index as a key to look up a shape directly.

#include "shape_child_list.h"

// Returns the child shape at the given index.
// The array pointer at offset 0xc leads to eight-byte entries with the child pointer first.
// @retail 0x2fc1f0
void const *c_physlib_shape_list::physlib_shape_list_get_child(long index) const
{
	return entries[index].child_shape;
}

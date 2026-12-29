// @flags /O2 /GL-
// A shape list returns an existing child for a shape key and leaves the caller's storage untouched.
// The array pointer at offset 0xc leads to eight-byte entries with the child pointer first.

#include "shape_child_list.h"

// @retail 0x2fc1d0
void const *c_physlib_shape_list::make_shape(dword index, void *storage) const
{
    return entries[index].child_shape;
}

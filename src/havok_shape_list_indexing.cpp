// @flags /O2 /GL-
// Havok (third-party physics library): reads the first word of an 8-byte
// entry of the array at offset 0xc.

#include "shape_child_list.h"

// Returns the child shape pointer at the specified list index.
// @retail 0x2fc1f0
void const *c_havok_shape_list::havok_shape_list_get_child(long index) const
{
    return entries[index].value;
}

// @flags /O2 /GL-
// Havok (third-party physics library): reads the first word of an 8-byte
// entry of the array at offset 0xc; the second argument is unused.

#include "shape_child_list.h"

// @retail 0x2fc1d0
void const *list_shape_2fc120::make_shape(dword index, void *storage) const
{
    return entries[index].value;
}

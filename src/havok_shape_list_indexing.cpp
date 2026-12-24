// @flags /O2 /GL-
// Havok (third-party physics library): reads the first word of an 8-byte
// entry of the array at offset 0xc.

#include "shape_child_list.h"

// @retail 0x2fc1f0
void const *list_shape_2fc120::function_2fc1f0(long index) const
{
    return entries[index].value;
}

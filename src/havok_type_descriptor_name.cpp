// @flags /O2 /GL-
// A Havok type descriptor returns the address of its name as a 32-bit value.
// Unnamed types return zero.
#include "havok_type_descriptor.h"

// @retail 0x2d95d0
long c_havok_type_descriptor::havok_type_descriptor_get_name() const
{
    return type_name;
}

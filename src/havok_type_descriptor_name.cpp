// @flags /O2 /GL-
// Havok (third-party physics library): a field accessor.
#include "havok_type_descriptor.h"

// Returns the name of the type.
// @retail 0x2d95d0
long c_havok_type_descriptor::havok_type_descriptor_get_name() const
{
    return type_name;
}

// @flags /O2 /GL-
// Havok (third-party physics library): returns a constant.

#include "paired_shape.h"

// @retail 0x2fe190
long c_pair_shape::shape_kind() const
{
    return 0x11;
}

// @flags /O2 /GL-
// Kind 0x11 selects the bounding volume agent. It tests the first shape before processing
// contacts with the second.

#include "paired_shape.h"

// @retail 0x2fe190
long c_pair_shape::shape_kind() const
{
    return 0x11;
}

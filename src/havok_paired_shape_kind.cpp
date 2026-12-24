// @flags /O2 /GL-
// Collision dispatch identifies a shape with separate bounds and ray targets by kind 0x11.

#include "paired_shape.h"

// @retail 0x2fe190
long c_pair_shape::shape_kind() const
{
    return 0x11;
}

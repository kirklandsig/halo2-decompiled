// @flags /O2 /GL-
// The paired shape identifies itself to the collision dispatcher as a bounding volume.
// The agent tests the first shape for overlap before processing contacts with the second.

#include "paired_shape.h"

// @retail 0x2fe190
long c_pair_shape::shape_kind() const
{
    return 0x11;
}

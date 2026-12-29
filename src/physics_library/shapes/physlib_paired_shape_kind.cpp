// @flags /O2 /GL-
// The paired shape identifies itself to the collision dispatcher as a bounding volume.
// The agent tests the first shape for overlap before processing contacts with the second.

#include "paired_shape.h"
#include "physlib_shape_type_names.h"

// @retail 0x2fe190
long c_pair_shape::shape_kind() const
{
	return _physlib_shape_type_bounding_volume;
}

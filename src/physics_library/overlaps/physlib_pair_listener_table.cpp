// @flags /O2 /GL-
// Initializes the broad-phase pair listener table with a default listener that ignores pair changes
// for every combination of collidable kinds. The broad phase finds overlapping bounding boxes, and
// a collidable is a physics body or query volume in collision detection. The world can then replace
// individual entries.

#include "physlib_pair_dispatch.h"

// @retail 0x3728b0
c_physlib_pair_dispatch_table::~c_physlib_pair_dispatch_table() {}

// @retail 0x372a40
c_physlib_pair_dispatch_table::c_physlib_pair_dispatch_table()
{
	for (long row = 0; row < k_physlib_broadphase_kind_count; ++row)
		for (long column = 0; column < k_physlib_broadphase_kind_count; ++column)
			slots[row][column] = &default_listener;
}

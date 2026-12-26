// @flags /O2 /GL-
// The broad phase starts with a listener that ignores pair changes for every combination
// of collidable kinds. The world can then replace individual entries.

#include "havok_pair_dispatch.h"

// @retail 0x3728b0
c_havok_pair_dispatch_table::~c_havok_pair_dispatch_table() {}

// @retail 0x372a40
c_havok_pair_dispatch_table::c_havok_pair_dispatch_table()
{
	for (long row = 0; row < k_havok_broadphase_kind_count; ++row)
		for (long column = 0; column < k_havok_broadphase_kind_count; ++column)
			slots[row][column] = &empty;
}

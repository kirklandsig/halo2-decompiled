// @flags /O2 /GL-
#include "havok_pair_dispatch.h"

// Selects a listener by the two collidable kinds and supplies a default that ignores pair changes.
// @retail 0x3728b0
c_havok_pair_dispatch_table::~c_havok_pair_dispatch_table() {}

// Selects a listener by the two collidable kinds and supplies a default that ignores pair changes.
// @retail 0x372a40
c_havok_pair_dispatch_table::c_havok_pair_dispatch_table()
{
	for (long row = 0; row < 8; ++row)
		for (long column = 0; column < 8; ++column)
			slots[row][column] = &empty;
}

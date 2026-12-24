// @flags /O2 /Ob1 /Gr /GL- /GX
// Collision filters and their collection interfaces have separate destructors here.
// This file enables exception handling for their cleanup.
#include "pair_filter_class.h"

// @retail 0x1c2520 deleting pair_collection_filter
// @retail 0x1c2540 deleting pair_ray_collection_filter
// @retail 0x1c3450 destructor pair_filter_base
// @retail 0x1c3440 destructor c_havok_collision_group_filter

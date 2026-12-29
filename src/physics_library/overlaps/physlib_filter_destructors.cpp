// @flags /O2 /Ob1 /Gr /GL- /GX
// These are the destructors for the group collision filter, its base and its two collection interfaces.
// The other two filter interfaces have no virtual destructor.
#include "pair_filter_class.h"

// @retail 0x1c2520 deleting pair_collection_filter
// @retail 0x1c2540 deleting pair_ray_collection_filter
// @retail 0x1c3450 destructor pair_filter_base
// @retail 0x1c3440 destructor c_physlib_collision_group_filter

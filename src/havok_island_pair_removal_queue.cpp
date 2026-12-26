// @flags /O2 /GL-
// When a fixed body leaves the world, its recorder queues ended overlaps here.
// After dispatch, havok_broadphase_remove_entity drains each affected island's queue.
#include "havok_growable_array.h"

struct s_havok_broadphase_collision_pair
{
	long first;
	long second;
};

HAVOK_GROWABLE_ARRAY(s_havok_removed_pair_array, s_havok_broadphase_collision_pair);

class c_havok_island_pair_removals
{
public:
	char unknown0[0x8c];
	s_havok_removed_pair_array pairs;

	void havok_island_queue_pair_removal(s_havok_broadphase_collision_pair const *pair);
};

// @retail 0x30dc30
void c_havok_island_pair_removals::havok_island_queue_pair_removal(s_havok_broadphase_collision_pair const *pair)
{
	pairs.append_copy(*pair);
}

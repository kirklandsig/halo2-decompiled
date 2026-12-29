// @flags /O2 /GL-
// When a fixed body leaves the world, its recorder queues ended overlaps here.
// After dispatch, physlib_broadphase_remove_entity drains each affected island's queue.
#include "physlib_pair_recorder.h"

// @retail 0x30dc30
void c_physlib_island_pair_removals::physlib_island_queue_pair_removal(s_physlib_broadphase_collision_pair const *pair)
{
	pairs.append_copy(*pair);
}

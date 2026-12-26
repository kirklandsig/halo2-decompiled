// @flags /O2 /GL-
// When a fixed body leaves the world, its recorder queues ended overlaps here.
// After dispatch, havok_broadphase_remove_entity drains each affected island's queue.
#include "havok_pair_recorder.h"

// @retail 0x30dc30
void c_havok_island_pair_removals::havok_island_queue_pair_removal(s_havok_broadphase_collision_pair const *pair)
{
	pairs.append_copy(*pair);
}

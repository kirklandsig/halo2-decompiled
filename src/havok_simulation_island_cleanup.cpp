// @flags /O2 /GL- /GX
// The island releases its arrays on destruction and handles changes to overlapping pairs
// through its broadphase listener.
#include "havok_simulation_island.h"

// Release the storage the island owns through its seven array destructors.
// The arrays hold entries of 4, 8 or 16 bytes.
// @retail 0x317280
c_havok_simulation_island::~c_havok_simulation_island()
{
}

// @retail 0x317fe0 deleting c_havok_simulation_island
// Destroy the island when called through its pair listener. The adjustment subtracts
// 0x1c from the listener address to recover the island address for the deleting destructor.
// @retail 0x317270 adjustor c_havok_simulation_island 0x1c

// Merge the new pair into the sorted list of overlaps.
// If the bodies belong to different islands, the selected island can defer insertion by queuing the pair.
// Both pair handlers receive the listener at offset 0x1c in the island.
void c_havok_simulation_island::pair_added(void const *pair)
{
	c_havok_broadphase_pair_listener &handler = *this;
	((c_havok_overlap_pair_merger &)handler).havok_island_add_pair((s_havok_overlap_key_pair const *)pair);
}

// Remove an overlap and mark the island for a split check.
// End the agent for a cached pair or remove a pending pair from the queue.
void c_havok_simulation_island::pair_removed(void const *pair)
{
	c_havok_broadphase_pair_listener &handler = *this;
	((c_havok_island_pair_cache &)handler).havok_island_remove_pair((s_havok_cached_pair_key const *)pair);
}

// @flags /O2 /GL- /GX
// A simulation island is a group of bodies that are solved together and sleep together. This file has its
// destructor, which releases its arrays, and the two calls that tell it when the bounds of two bodies start or
// stop overlapping. The calls come from the broad phase, the test of bounding boxes before any detailed shape
// test, through the island's pair listener.
#include "physlib_simulation_island.h"

// Release the storage the island owns through its seven array destructors.
// The arrays hold entries of 4, 8 or 16 bytes.
// @retail 0x317280
c_physlib_simulation_island::~c_physlib_simulation_island()
{
}

// @retail 0x317fe0 deleting c_physlib_simulation_island
// Destroy the island when called through its pair listener. The adjustment subtracts
// 0x1c from the listener address to recover the island address for the deleting destructor.
// @retail 0x317270 adjustor c_physlib_simulation_island 0x1c

// Merge the new pair into the sorted list of overlaps.
// If the bodies belong to different islands and the other island cannot accept pairs directly, the pair waits
// in the other island's queue.
// Both pair handlers receive the listener at offset 0x1c in the island.
void c_physlib_simulation_island::pair_added(void const *pair)
{
	c_physlib_broadphase_pair_listener &handler = *this;
	((c_physlib_overlap_pair_merger &)handler).physlib_island_add_pair((s_physlib_overlap_key_pair const *)pair);
}

// Removes an overlap and marks the island, so that the world can check later whether its bodies now form
// separate groups. If the pair has a collision agent, which finds its contacts, the agent ends.
// A pair that still waits in a queue is taken out of it.
void c_physlib_simulation_island::pair_removed(void const *pair)
{
	c_physlib_broadphase_pair_listener &handler = *this;
	((c_physlib_island_pair_cache &)handler).physlib_island_remove_pair((s_physlib_cached_pair_key const *)pair);
}

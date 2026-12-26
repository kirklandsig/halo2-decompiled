// @flags /O2 /GL- /GX
// The island releases its arrays on destruction and handles changes to overlapping pairs
// through its broadphase listener.
#include "havok_simulation_island.h"

// The seven array destructors release owned storage for entries of 4, 8 or 16 bytes.
// @retail 0x317280
c_havok_simulation_island::~c_havok_simulation_island()
{
}

// @retail 0x317fe0 deleting c_havok_simulation_island
// The deleting destructor also accepts calls through the pair listener at offset 0x1c.
// @retail 0x317270 adjustor c_havok_simulation_island 0x1c

struct s_havok_overlap_key_pair;
struct s_havok_cached_pair_key;

class c_havok_overlap_pair_merger
{
public:
	void havok_island_add_pair(s_havok_overlap_key_pair const *pair);
};

class c_havok_island_pair_cache
{
public:
	void havok_island_remove_pair(s_havok_cached_pair_key const *pair);
};

// Both handlers receive the listener at offset 0x1c. The first merges new pairs into the sorted list.
// If the bodies belong to different islands, the selected island can defer insertion by queuing the pair.
void c_havok_simulation_island::slot_1(void const *pair)
{
	c_havok_broadphase_pair_listener &handler = *this;
	((c_havok_overlap_pair_merger &)handler).havok_island_add_pair((s_havok_overlap_key_pair const *)pair);
}

// The second handler marks the island for a split check and ends the agent for a cached pair.
// If the pair is still pending, it removes the pair from the queue.
void c_havok_simulation_island::slot_2(void const *pair)
{
	c_havok_broadphase_pair_listener &handler = *this;
	((c_havok_island_pair_cache &)handler).havok_island_remove_pair((s_havok_cached_pair_key const *)pair);
}

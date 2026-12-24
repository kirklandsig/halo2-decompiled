// @flags /O2 /GL- /GX
// Havok (third-party physics library): the destructor of an object built on
// two interfaces that owns seven arrays (of 4-, 16- and 8-byte elements),
// each giving its storage back to the allocator unless it does not own it.
#include "havok_simulation_island.h"

// Owns body, action, constraint and pair lists and tracks their usage and changes.
// @retail 0x317280
c_havok_simulation_island::~c_havok_simulation_island()
{
}

// Merges a new pair into the sorted list with an agent, or queues it on the other island.
// @retail 0x317fe0 deleting c_havok_simulation_island
// the deleting destructor reached through the second interface, at 0x1c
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

// Both operations take the secondary interface at offset 0x1c.
void c_havok_simulation_island::slot_1(void const *pair)
{
	c_havok_broadphase_pair_listener &handler = *this;
	((c_havok_overlap_pair_merger &)handler).havok_island_add_pair((s_havok_overlap_key_pair const *)pair);
}

void c_havok_simulation_island::slot_2(void const *pair)
{
	c_havok_broadphase_pair_listener &handler = *this;
	((c_havok_island_pair_cache &)handler).havok_island_remove_pair((s_havok_cached_pair_key const *)pair);
}

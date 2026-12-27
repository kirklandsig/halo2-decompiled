// @flags /O2 /GL-
// The world queues pairs of connected bodies so it can merge their simulation islands later.
// It looks up their islands when it drains the queue because an earlier merge may already have joined them.
#include "havok_island_membership.h"

// @retail 0x30d160
void c_havok_island_merge_queue::havok_world_queue_island_merge(long first_body_address, long second_body_address)
{
	pairs.resize(pairs.size + 1);
	pairs.data[pairs.size - 1].first = first_body_address;
	pairs.data[pairs.size - 1].second = second_body_address;
}

// @flags /O2 /GL-
// The world queues pairs of connected bodies so it can merge their simulation islands later.
// It looks up their islands when it drains the queue because an earlier merge may already have joined them.
#include "physlib_island_membership.h"

// @retail 0x30d160
void c_physlib_island_merge_queue::physlib_world_queue_island_merge(long first_body_address, long second_body_address)
{
	pairs.resize(pairs.size + 1);
	pairs.data[pairs.size - 1].first = first_body_address;
	pairs.data[pairs.size - 1].second = second_body_address;
}

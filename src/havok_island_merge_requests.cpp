// @flags /O2 /GL-
// The world queues connected bodies in pairs so it can merge their simulation islands later.
#include "havok_growable_array.h"

struct s_havok_island_merge_pair
{
	long first;
	long second;
};

HAVOK_GROWABLE_ARRAY(s_havok_island_merge_requests, s_havok_island_merge_pair);

class c_havok_island_merge_queue
{
public:
	char unknown0[0x20];
	s_havok_island_merge_requests pairs;

	void havok_world_queue_island_merge(long first, long second);
};

// @retail 0x30d160
void c_havok_island_merge_queue::havok_world_queue_island_merge(long first, long second)
{
	pairs.resize(pairs.size + 1);
	pairs.data[pairs.size - 1].first = first;
	pairs.data[pairs.size - 1].second = second;
}

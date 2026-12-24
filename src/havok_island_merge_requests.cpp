// @flags /O2 /GL-
// Havok (third-party physics library): appends a pair of words to an object's
// list.
#include "growable_array_2d91d0.h"

struct s_havok_island_merge_pair
{
	long first;
	long second;
};

ELEMENTS_2D91D0(s_havok_island_merge_requests, s_havok_island_merge_pair);

class c_havok_island_merge_queue
{
public:
	char unknown0[0x20];
	s_havok_island_merge_requests pairs;

	void havok_world_queue_island_merge(long first, long second);
};

// Queues two connected bodies so the world can merge their simulation islands.
// @retail 0x30d160
void c_havok_island_merge_queue::havok_world_queue_island_merge(long first, long second)
{
	pairs.resize(pairs.size + 1);
	pairs.data[pairs.size - 1].first = first;
	pairs.data[pairs.size - 1].second = second;
}

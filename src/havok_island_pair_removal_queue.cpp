// @flags /O2 /GL-
// Havok (third-party physics library): appends a pair of words to an object's
// list.
#include "growable_array_2d91d0.h"

struct s_havok_removed_collision_pair
{
	long first;
	long second;
};

ELEMENTS_2D91D0(s_havok_removed_pair_array, s_havok_removed_collision_pair);

class c_havok_island_pair_removals
{
public:
	char unknown0[0x8c];
	s_havok_removed_pair_array pairs;

	void havok_island_queue_pair_removal(s_havok_removed_collision_pair const *pair);
};

// Appends an ended collision pair to the list of pairs the island must remove.
// @retail 0x30dc30
void c_havok_island_pair_removals::havok_island_queue_pair_removal(s_havok_removed_collision_pair const *pair)
{
	pairs.append_copy(*pair);
}

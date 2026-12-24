// @flags /O2 /GL-
// Havok (third-party physics library): a query between the two sides of a
// pair run with the sides the other way round.
#include "havok_agent_queries.h"

// Passes on a filter update when the transform shape is the second one.
// @retail 0x2ed4c0
void c_havok_transform_filter_view::havok_transform_agent_update_filter_swapped(void const *a, void const *b, void *collector)
{
	havok_transform_agent_update_filter(b, a, collector);
}

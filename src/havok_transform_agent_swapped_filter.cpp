// @flags /O2 /GL-
// Havok swaps the pair for a collision filter update when the transform shape comes second.
#include "havok_agent_queries.h"

// @retail 0x2ed4c0
void c_havok_transform_filter_view::havok_transform_agent_update_filter_swapped(void const *a, void const *b, void *collector)
{
	havok_transform_agent_update_filter(b, a, collector);
}

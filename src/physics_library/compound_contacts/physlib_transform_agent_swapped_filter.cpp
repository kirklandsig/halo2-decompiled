// @flags /O2 /GL-
// The physics library swaps the pair for a collision filter update when the transform shape comes second.
#include "physlib_agent_queries.h"

// @retail 0x2ed4c0
void c_physlib_transform_filter_view::physlib_transform_agent_update_filter_swapped(
	void const *other_body, void const *transform_body, void *input)
{
	physlib_transform_agent_update_filter(transform_body, other_body, input);
}

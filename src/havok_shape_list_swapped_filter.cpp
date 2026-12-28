// @flags /O2 /GL-
// Updates the child agents of a shape list when the collision filter changes.
// When the shape list comes second, the agent swaps the bodies so the filter can
// check each child against the other shape. The list-first method then creates, refreshes
// or releases the agent of each child.

#include "havok_shape_list_swapped.h"

// @retail 0x2edff0
void c_havok_shape_list_agent::havok_shape_list_agent_update_filter_swapped(
	s_havok_shape_list_dispatch_shape **other, s_havok_shape_list_body const *list_body,
	s_havok_shape_list_query_input const *context)
{
	havok_shape_list_agent_update_filter(list_body, other, context);
}

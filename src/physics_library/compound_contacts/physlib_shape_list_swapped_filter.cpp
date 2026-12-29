// @flags /O2 /GL-
// Each child agent handles collisions between one child and the other body.
// When the shape list comes second, this method swaps the bodies because
// physlib_shape_list_agent_update_filter expects the list first.
// That method checks the filter for each child and creates, updates or releases its agent as needed.
// A child that remains rejected keeps the shared empty agent.

#include "physlib_shape_list_swapped.h"

// @retail 0x2edff0
void c_physlib_shape_list_agent::physlib_shape_list_agent_update_filter_swapped(
	s_physlib_shape_list_dispatch_shape **other, s_physlib_shape_list_body const *list_body,
	s_physlib_shape_list_query_input const *context)
{
	physlib_shape_list_agent_update_filter(list_body, other, context);
}

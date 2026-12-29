// @flags /O2 /GL- /GX
// The factory creates an agent with one contact slot per ray.
// The multiray agent takes the rays first, even when the caller asks for closest points in reverse order.
#include "physlib_flip_collectors.h"
#include "physlib_multiray_agents.h"
#include "physlib_multiray_convex_creation.h"

// Returns a new agent with all ray contacts inactive. The collision input begins with the dispatcher pointer.
// @retail 0x2f93e0
c_physlib_multiray_convex_agent *__cdecl physlib_multiray_convex_agent_create(
	s_physlib_multiray_body const *multiray_body, c_physlib_shape_type_view **convex_body,
	s_physlib_transform_factory_table **collision_input, long contact_manager)
{
	return new c_physlib_multiray_convex_agent(multiray_body, convex_body, collision_input, contact_manager);
}

typedef c_physlib_flip_point_collector c_physlib_convex_multiray_flip_collector;

// Reports closest points with the convex body first. The test takes the rays first.
// The collector restores the caller's body order by moving the point along the normal and reversing the normal.
// @retail 0x2f9440
void c_physlib_convex_multiray_agent::get_closest_points(s_physlib_multiray_agent_body const *convex_body, s_physlib_multiray_agent_body const *multiray_body, void const *input, c_physlib_multiray_agent_collector *collector)
{
	c_physlib_convex_multiray_flip_collector flipped_collector(collector);
	physlib_multiray_convex_agent_closest(multiray_body, convex_body, input,
		(c_physlib_multiray_agent_collector *)&flipped_collector);
}

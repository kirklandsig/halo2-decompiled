// @flags /O2 /GL- /GX
// The factory creates an agent with one contact slot per ray.
// The multiray agent takes the rays first, even when the caller asks for closest points in reverse order.
#include "havok_flip_collectors.h"
#include "havok_multiray_agents.h"
#include "havok_multiray_convex_creation.h"

// Returns a new agent with all ray contacts inactive. The collision input begins with the dispatcher pointer.
// @retail 0x2f93e0
c_havok_multiray_convex_agent *__cdecl havok_multiray_convex_agent_create(
	s_havok_multiray_body const *multiray_body, c_havok_transform_type_view **convex_body,
	s_havok_transform_factory_table **collision_input, long contact_manager)
{
	return new c_havok_multiray_convex_agent(multiray_body, convex_body, collision_input, contact_manager);
}

typedef c_havok_flip_point_collector c_havok_convex_multiray_flip_collector;

// Reports closest points with the convex body first. The test takes the rays first.
// The collector restores the caller's body order by moving the point along the normal and reversing the normal.
// @retail 0x2f9440
void c_havok_convex_multiray_agent::get_closest_points(s_havok_multiray_agent_body const *convex_body, s_havok_multiray_agent_body const *multiray_body, void const *input, c_havok_multiray_agent_collector *collector)
{
	c_havok_convex_multiray_flip_collector flipped_collector(collector);
	havok_multiray_convex_agent_closest(multiray_body, convex_body, input,
		(c_havok_multiray_agent_collector *)&flipped_collector);
}

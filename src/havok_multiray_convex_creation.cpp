// @flags /O2 /GL- /GX
// The multiray agent takes the rays first, even when the caller asks for closest points in reverse order.
#include "havok_flip_collectors.h"
#include "havok_multiray_agents.h"
#include "havok_multiray_convex_creation.h"

// @retail 0x2f93e0
c_havok_multiray_convex_agent *__cdecl havok_multiray_convex_agent_create(s_havok_multiray_body const *multiray_body, c_havok_transform_type_view **convex_body, s_havok_transform_factory_table **dispatcher, long contact_manager)
{
	return new c_havok_multiray_convex_agent(multiray_body, convex_body, dispatcher, contact_manager);
}

struct s_havok_multiray_agent_body;
class c_havok_multiray_agent_collector;

typedef c_havok_flip_point_collector c_havok_convex_multiray_flip_collector;

// The collector flips each hit back into the caller's body order.
// @retail 0x2f9440
void c_havok_convex_multiray_agent::get_closest_points(s_havok_multiray_agent_body const *convex_body, s_havok_multiray_agent_body const *multiray_body, void const *input, c_havok_multiray_agent_collector *collector)
{
	c_havok_convex_multiray_flip_collector flipped_collector(collector);
	havok_multiray_convex_agent_closest(multiray_body, convex_body, input,
		(c_havok_multiray_agent_collector *)&flipped_collector);
}

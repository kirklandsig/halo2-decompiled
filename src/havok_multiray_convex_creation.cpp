// @flags /O2 /GL- /GX
// Havok (third-party physics library): makes a new object for a pair of
// shapes whose first holds a number of parts (0x2f8ff0).
#include "havok_flip_collectors.h"
#include "havok_multiray_agents.h"

// Creates the agent of a multiray shape and a convex shape.
// @retail 0x2f93e0
c_havok_multiray_convex_agent *__cdecl havok_multiray_convex_agent_create(s_havok_multiray_body const *description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_multiray_convex_agent(description, other, dispatcher, arg_3);
}

struct s_havok_multiray_agent_body;
class c_havok_multiray_agent_collector;

typedef c_havok_flip_point_collector c_havok_convex_multiray_flip_collector;

// the rays query with the two sides the other way round, its hits passed on
// as seen from the other side
// @retail 0x2f9440
void c_havok_convex_multiray_agent::get_closest_points(s_havok_multiray_agent_body const *b, s_havok_multiray_agent_body const *a, void const *input, c_havok_multiray_agent_collector *collector)
{
	c_havok_convex_multiray_flip_collector flipped(collector);
	havok_multiray_convex_agent_closest(a, b, input, (c_havok_multiray_agent_collector *)&flipped);
}

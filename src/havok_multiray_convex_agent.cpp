// @flags /O2 /GL- /GX
// Initialize one inactive contact slot for each ray in the shape.
// The penetration query reports nothing in either body order.
#include "havok_multiray_agents.h"
#include "havok_phantom_agent.h"

// @retail 0x2f8ff0
c_havok_multiray_convex_agent::c_havok_multiray_convex_agent(s_havok_multiray_body const *multiray_body, c_havok_transform_type_view **convex_body, s_havok_transform_factory_table **dispatcher, long manager) :
	c_ray_pair_storage(manager)
{
	long ray_count = multiray_body->shape->ray_count;
	parts.resize(ray_count);
	for (long i = 0; i < ray_count; i++)
	{
		parts.data[i].valid.value = 0;
	}
}

// Neither body order reports penetrations through this query.
void c_havok_multiray_convex_agent::get_penetrations(void const *first_body, void const *second_body, void const *input, void *collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(
		(long)first_body, (long)second_body, (long)input, (long)collector);
}

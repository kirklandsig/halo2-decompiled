// @flags /O2 /GL- /GX
// A multiray agent starts with one inactive contact slot for each ray in the shape.
#include "havok_multiray_agents.h"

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

class c_havok_body_pair_listener;
class c_havok_pair_query_defaults
{
public:
	virtual ~c_havok_pair_query_defaults() {}
	virtual void havok_phantom_agent_penetrations(long a, long b, long c, c_havok_body_pair_listener *listener);
	virtual void havok_phantom_agent_ignore_query(long a, long b, long c, long d);
	virtual void havok_phantom_agent_ignore_cast(long a, long b, long c, long d, long e);
};

// Neither body order reports penetrations through this query.
void c_havok_multiray_convex_agent::get_penetrations(void const *first_body, void const *second_body, void const *input, void *collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(
		(long)first_body, (long)second_body, (long)input, (long)collector);
}

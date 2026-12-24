// @flags /O2 /GL- /GX
// Havok (third-party physics library): the object kept for a pair of shapes
// whose first holds a number of parts: one cleared flag per part.
#include "havok_multiray_agents.h"

// Casts the rays of one shape against a convex shape and retains a contact for each ray that hits.
// @retail 0x2f8ff0
c_havok_multiray_convex_agent::c_havok_multiray_convex_agent(s_havok_multiray_body const *description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3) :
	c_ray_pair_storage(arg_3)
{
	long count = description->shape->part_count;
	parts.resize(count);
	for (long i = 0; i < count; i++)
	{
		parts.data[i].flag = 0;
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

// Both part-pair orders use the same four-argument empty query.
void c_havok_multiray_convex_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query((long)a, (long)b, (long)input, (long)collector);
}

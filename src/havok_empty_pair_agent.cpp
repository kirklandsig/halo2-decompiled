// @flags /O2 /GL-
// Havok (third-party physics library): an object whose pointer at +8 starts
// empty.

#include "empty_pair_agent.h"

void callback_empty();

class c_havok_body_pair_listener;
class c_havok_pair_query_defaults
{
public:
	virtual ~c_havok_pair_query_defaults() {}
	virtual void havok_phantom_agent_penetrations(long a, long b, long c, c_havok_body_pair_listener *listener);
	virtual void havok_phantom_agent_ignore_query(long a, long b, long c, long d);
	virtual void havok_phantom_agent_ignore_cast(long a, long b, long c, long d, long e);
};

// Accepts pair queries without reporting hits or releasing the shared agent on cleanup.
// @retail 0x301a50
c_havok_empty_pair_agent::c_havok_empty_pair_agent()
{
}

void c_havok_empty_pair_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query((long)a, (long)b, (long)input, (long)collector);
}

void c_havok_empty_pair_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query((long)a, (long)b, (long)input, (long)collector);
}

void c_havok_empty_pair_agent::cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_cast((long)a, (long)b, (long)input, (long)collector, (long)start);
}

void c_havok_empty_pair_agent::process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query((long)a, (long)b, (long)input, (long)collector);
}

void c_havok_empty_pair_agent::cleanup()
{
	callback_empty();
}

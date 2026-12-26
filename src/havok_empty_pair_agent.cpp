// @flags /O2 /GL-
// The shared empty agent has no contact manager and reports no hits for any pair query.

#include "empty_pair_agent.h"
#include "game_subsystem_callbacks.h"

class c_havok_body_pair_listener;
class c_havok_pair_query_defaults
{
public:
	virtual ~c_havok_pair_query_defaults() {}
	virtual void havok_phantom_agent_penetrations(long first_body, long second_body, long collision_input, c_havok_body_pair_listener *listener);
	virtual void havok_phantom_agent_ignore_query(long first_body, long second_body, long collision_input, long collector);
	virtual void havok_phantom_agent_ignore_cast(long first_body, long second_body, long collision_input, long collector, long start_collector);
};

// @retail 0x301a50
c_havok_empty_pair_agent::c_havok_empty_pair_agent()
{
}

void c_havok_empty_pair_agent::get_penetrations(void const *first_body, void const *second_body, void const *input, void *collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(
		(long)first_body, (long)second_body, (long)input, (long)collector);
}

void c_havok_empty_pair_agent::get_closest_points(void const *first_body, void const *second_body, void const *input, void *collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(
		(long)first_body, (long)second_body, (long)input, (long)collector);
}

void c_havok_empty_pair_agent::cast_pair(void const *first_body, void const *second_body, void const *input, void *collector, void *start_collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_cast(
		(long)first_body, (long)second_body, (long)input, (long)collector, (long)start_collector);
}

void c_havok_empty_pair_agent::process_contacts(void const *first_body, void const *second_body, void const *input, s_havok_collision_output *collector)
{
	((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(
		(long)first_body, (long)second_body, (long)input, (long)collector);
}

// Pair lists call cleanup when they drop the agent, but other lists may still use it.
void c_havok_empty_pair_agent::cleanup()
{
	callback_empty();
}

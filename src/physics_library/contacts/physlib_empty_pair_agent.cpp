// @flags /O2 /GL-
// The shared empty agent stands in for pairs of shapes that the collision filter rejects.
// An agent tests one pair of shapes and manages their contacts. The empty one has no contact manager
// and reports no hits for any pair query.

#include "empty_pair_agent.h"
#include "physlib_phantom_agent.h"
#include "game_subsystem_callbacks.h"

// Creates the shared agent with a null contact manager.
// @retail 0x301a50
c_physlib_empty_pair_agent::c_physlib_empty_pair_agent()
{
}

// Reports no overlapping bodies. The default query methods take the addresses as longs.
void c_physlib_empty_pair_agent::get_penetrations(void const *first_body, void const *second_body, void const *input, void *collector)
{
	((c_physlib_pair_query_defaults *)this)->c_physlib_pair_query_defaults::physlib_phantom_agent_ignore_query(
		(long)first_body, (long)second_body, (long)input, (long)collector);
}

// Reports no closest points for this pair.
void c_physlib_empty_pair_agent::get_closest_points(void const *first_body, void const *second_body, void const *input, void *collector)
{
	((c_physlib_pair_query_defaults *)this)->c_physlib_pair_query_defaults::physlib_phantom_agent_ignore_query(
		(long)first_body, (long)second_body, (long)input, (long)collector);
}

// Reports no hit at the start or along the sweep.
void c_physlib_empty_pair_agent::cast_pair(void const *first_body, void const *second_body, void const *input, void *collector, void *start_collector)
{
	((c_physlib_pair_query_defaults *)this)->c_physlib_pair_query_defaults::physlib_phantom_agent_ignore_cast(
		(long)first_body, (long)second_body, (long)input, (long)collector, (long)start_collector);
}

// Leaves the contact array unchanged.
void c_physlib_empty_pair_agent::process_contacts(void const *first_body, void const *second_body, void const *input, s_physlib_collision_output *output)
{
	((c_physlib_pair_query_defaults *)this)->c_physlib_pair_query_defaults::physlib_phantom_agent_ignore_query(
		(long)first_body, (long)second_body, (long)input, (long)output);
}

// Leaves the shared empty agent alive when a pair list drops it.
// Other lists may still use it.
void c_physlib_empty_pair_agent::cleanup()
{
	callback_empty();
}

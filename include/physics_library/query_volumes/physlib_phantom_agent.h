/* Phantom shapes report overlaps without generating contacts. At entry and exit each phantom
   receives its own root body (the outermost parent) first and the other root second. */

#ifndef PHYSLIB_PHANTOM_AGENT_H
#define PHYSLIB_PHANTOM_AGENT_H

struct s_physlib_collision_dispatcher;

/* Registers the phantom agent with the dispatcher for a phantom on either side of a pair, against any shape.
   Overlap queries report the pair without a shape test.
   Closest point queries and linear casts report no hits. */
void __cdecl physlib_phantom_agent_register(s_physlib_collision_dispatcher *dispatcher);

class c_physlib_body_pair_listener;

/* Shared answers to pair queries that test no shapes. The first reports the pair and the other two do nothing.
   Phantoms report the pair on overlap. Empty and multiray agents also use the handlers that ignore queries. */
class c_physlib_pair_query_defaults
{
public:
	virtual ~c_physlib_pair_query_defaults() {}
	virtual void physlib_phantom_agent_penetrations(long first_body, long second_body,
		long collision_input, c_physlib_body_pair_listener *listener);
	/* Leaves the query collector or collision output untouched. */
	virtual void physlib_phantom_agent_ignore_query(long first_body, long second_body,
		long collision_input, long output);
	virtual void physlib_phantom_agent_ignore_cast(long first_body, long second_body,
		long collision_input, long collector, long start_collector);
};

#endif

/* Phantom shapes report overlaps without generating contacts. At entry and exit each phantom
   receives its own root body (the outermost parent) first and the other root second. */

#ifndef HAVOK_PHANTOM_AGENT_H
#define HAVOK_PHANTOM_AGENT_H

struct s_havok_collision_dispatcher;

/* Register either order against any shape. Overlap queries report the pair without a shape test.
   Closest point queries and linear casts report no hits. */
void __cdecl havok_phantom_agent_register(s_havok_collision_dispatcher *table);

class c_havok_body_pair_listener;

/* Phantoms report the pair on overlap. Empty and multiray agents also use the handlers that ignore queries. */
class c_havok_pair_query_defaults
{
public:
	virtual ~c_havok_pair_query_defaults() {}
	virtual void havok_phantom_agent_penetrations(long first_body, long second_body,
		long collision_input, c_havok_body_pair_listener *listener);
	/* Leaves the query collector or collision output untouched. */
	virtual void havok_phantom_agent_ignore_query(long first_body, long second_body,
		long collision_input, long output);
	virtual void havok_phantom_agent_ignore_cast(long first_body, long second_body,
		long collision_input, long collector, long start_collector);
};

#endif

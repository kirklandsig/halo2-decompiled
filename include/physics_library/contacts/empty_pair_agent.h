/* Shape pairs rejected by the collision filter share this agent. It reports no hits or contacts. */

#ifndef EMPTY_PAIR_AGENT_H
#define EMPTY_PAIR_AGENT_H

#include "shape_pair_queries.h"

/* The empty agent needs no contact manager. */
class c_physlib_empty_agent_base : public c_shape_pair_queries
{
public:
	c_physlib_empty_agent_base() : c_shape_pair_queries(0) {}
};

/* Every pair list can hold the same agent. Dropping it leaves it alive for the other lists. */
class c_physlib_empty_pair_agent : public c_physlib_empty_agent_base
{
public:
	c_physlib_empty_pair_agent();
	virtual void get_penetrations(void const *first_body, void const *second_body,
		void const *input, void *collector);
	virtual void get_closest_points(void const *first_body, void const *second_body,
		void const *input, void *collector);
	virtual void cast_pair(void const *first_body, void const *second_body,
		void const *input, void *collector, void *start_collector);
	virtual void process_contacts(void const *first_body, void const *second_body,
		void const *input, s_physlib_collision_output *output);
	virtual void cleanup();
};

/* Static storage returned by physlib_get_empty_pair_agent. */
struct s_physlib_empty_agent_storage
{
	c_physlib_empty_pair_agent agent;
};

#endif

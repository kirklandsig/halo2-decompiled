#ifndef EMPTY_PAIR_AGENT_H
#define EMPTY_PAIR_AGENT_H
#include "shape_pair_queries.h"

class c_havok_empty_agent_base : public c_shape_pair_queries
{
public:
	c_havok_empty_agent_base() : c_shape_pair_queries(0) {}
};

// Retail 0x41357c. The shared empty agent accepts every query without
// adding a result. Releasing a list entry leaves this singleton alive.
class c_havok_empty_pair_agent : public c_havok_empty_agent_base
{
public:
	c_havok_empty_pair_agent();
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
	virtual void cleanup();
};

struct s_havok_empty_agent_storage
{
	c_havok_empty_pair_agent agent;
};
#endif

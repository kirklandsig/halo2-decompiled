#ifndef EMPTY_PAIR_AGENT_H
#define EMPTY_PAIR_AGENT_H
#include "shape_pair_queries.h"

class base_301a50 : public c_shape_pair_queries
{
public:
	base_301a50() : c_shape_pair_queries(0) {}
};

// Retail 0x41357c. The shared empty agent accepts every query without
// adding a result. Releasing a list entry leaves this singleton alive.
class holder_301a50 : public base_301a50
{
public:
	holder_301a50();
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector);
	virtual void cleanup();
};

struct object_4805a4
{
	holder_301a50 agent;
};
#endif

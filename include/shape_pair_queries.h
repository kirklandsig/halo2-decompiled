// Collision agents share eight operations for testing a pair of shapes and managing their contacts.
// The order of the two shapes matters unless the agent reports that it is symmetric.

#ifndef SHAPE_PAIR_QUERIES_H
#define SHAPE_PAIR_QUERIES_H
#include "pair_agent_base.h"

struct s_havok_swapped_contact_collector;

class __declspec(novtable) c_shape_pair_queries : public c_valued_pair_query
{
public:
	explicit c_shape_pair_queries(long value) : c_valued_pair_query(value) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector) = 0;
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector) = 0;

	// The default cast checks the closest points at each step along the line. The optional
	// second collector receives contacts at the starting position with their separation distances.
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		havok_pair_agent_linear_cast(a, b, input, collector, start);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector) = 0;
	virtual void cleanup() = 0;
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, void const *input) { callback_ignore_three_arguments(a, b, input); }
};
#endif

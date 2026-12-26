/* Collision agents test a pair of shapes and manage their contacts. Agents that reverse the
   shape order for a query report that through is_swapped. */

#ifndef SHAPE_PAIR_QUERIES_H
#define SHAPE_PAIR_QUERIES_H

#include "pair_agent_base.h"

struct s_havok_collision_output;

/* The agent keeps the contact manager for this pair. The default filter update does nothing. */
class __declspec(novtable) c_shape_pair_queries : public c_valued_pair_query
{
public:
	explicit c_shape_pair_queries(long manager) : c_valued_pair_query(manager) {}
	virtual void get_penetrations(void const *first_body, void const *second_body, void const *input,
		void *collector) = 0;
	virtual void get_closest_points(void const *first_body, void const *second_body, void const *input,
		void *collector) = 0;

	/* The default cast checks the closest points at each step along the line. If the initial
	   separation is below the query tolerance, the optional second collector gets that contact
	   with its separation distance instead of a fraction of the path. */
	virtual void cast_pair(void const *first_body, void const *second_body, void const *input,
		void *collector, void *start_collector)
	{
		havok_pair_agent_linear_cast(first_body, second_body, input, collector, start_collector);
	}
	virtual void process_contacts(void const *first_body, void const *second_body, void const *input,
		s_havok_collision_output *collector) = 0;
	virtual void cleanup() = 0;
	virtual void is_swapped(bool *result) { *result = false; }
	virtual void update_filter(void const *first_body, void const *second_body, void const *input)
	{
		callback_ignore_three_arguments(first_body, second_body, input);
	}
};

#endif

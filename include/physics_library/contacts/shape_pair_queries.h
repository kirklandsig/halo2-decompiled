/* Collision agents test a pair of shapes and manage their contacts. c_shape_pair_queries declares the
   calls that such an agent answers. is_swapped writes true if the agent takes the bodies in reverse order.
   An agent can reverse the bodies internally and still write false through the result
   pointer passed to is_swapped. */

#ifndef SHAPE_PAIR_QUERIES_H
#define SHAPE_PAIR_QUERIES_H

#include "pair_agent_base.h"

struct s_physlib_collision_output;

/* The agent keeps the contact manager for this pair. The default filter update does nothing. */
class __declspec(novtable) c_shape_pair_queries : public c_physlib_pair_agent_with_contact_manager
{
public:
	explicit c_shape_pair_queries(long manager) : c_physlib_pair_agent_with_contact_manager(manager) {}

	/* Report overlapping pairs of bodies to the collector. */
	virtual void get_penetrations(void const *first_body, void const *second_body, void const *input,
		void *collector) = 0;

	/* Report nearby points with their surface normals and signed separations. A negative gap means overlap. */
	virtual void get_closest_points(void const *first_body, void const *second_body, void const *input,
		void *collector) = 0;

	/* The default cast sweeps the first body past the second. The main collector gets the hit
	   as a fraction of the path. If the initial gap is below the query tolerance, start_collector
	   gets the nearest starting contact and its signed gap, even if the sweep misses. It may be null. */
	virtual void cast_pair(void const *first_body, void const *second_body, void const *input,
		void *collector, void *start_collector)
	{
		physlib_pair_agent_linear_cast(first_body, second_body, input, collector, start_collector);
	}

	/* Update the pair's contact IDs and append accepted contacts to the shared output. */
	virtual void process_contacts(void const *first_body, void const *second_body, void const *input,
		s_physlib_collision_output *output) = 0;

	/* Release the contacts and destroy the agent. The shared empty agent ignores this call. */
	virtual void cleanup() = 0;

	virtual void is_swapped(bool *result) { *result = false; }
	virtual void update_filter(void const *first_body, void const *second_body, void const *input)
	{
		ignore_filter_change(first_body, second_body, input);
	}
};

#endif

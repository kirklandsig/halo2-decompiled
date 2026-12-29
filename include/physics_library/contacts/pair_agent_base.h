/* The base classes of the collision agents. The physics library keeps an agent for each pair of
   shapes that may touch. The agent tests the pair and manages its contacts. Some agents can sweep one
   shape past the other or keep a contact manager for the pair. The contact manager accepts or refuses
   each contact and gives an accepted one its ID. */

#ifndef PAIR_AGENT_BASE_H
#define PAIR_AGENT_BASE_H

#include "pair_agent_allocation.h"
#include "physlib_reference_base.h"
#include "physics_allocator.h"

/* Every pair agent is reference counted and uses allocation tag 0x1a. */
class c_physlib_pair_agent_base : public c_physlib_reference_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_pair_agent_memory_class)
	c_physlib_pair_agent_base() {}
	explicit c_physlib_pair_agent_base(e_physlib_preserve_reference_count keep) : c_physlib_reference_base(keep) {}
};

/* Agents that can sweep the first body along a line. Construction preserves the reference count. */
class c_physlib_pair_cast_agent : public c_physlib_pair_agent_base
{
public:
	c_physlib_pair_cast_agent() : c_physlib_pair_agent_base(count_untouched) {}

	/* Ignores changes to the filter that decides which bodies may collide. The contact listener shape
	   also uses this callback for ray queries. */
	void ignore_filter_change(void const *first_argument, void const *second_argument, void const *third_argument);

	/* Sweep the first body toward the second. Read cast_input as an s_physlib_linear_cast_input
	   (physlib_pair_linear_cast.cpp). Report a hit to hit_collector as a fraction of its displacement.
	   Before testing whether the bodies approach, send the nearest starting contact and its
	   separation to the optional start_collector if the separation is below the requested tolerance. */
	void physlib_pair_agent_linear_cast(void const *first_body, void const *second_body,
		void const *cast_input, void *hit_collector, void *start_collector);

	/* Sweep the convex body against the rays. Read input as an s_physlib_swapped_cast_query
	   (physlib_reversed_cast.h). The multiray agent expects the rays first, so move them in
	   the opposite direction and restore the original body order in the hits for both collectors. */
	void physlib_convex_multiray_agent_cast(void const *convex_body, void const *multiray_body,
		void const *input, void *collector, void *start_collector);
};

class c_physlib_single_contact_owner;

/* A pair agent that keeps the contact manager of its pair. contact_manager and owner are the same value. */
class c_physlib_pair_agent_with_contact_manager : public c_physlib_pair_cast_agent
{
public:
	explicit c_physlib_pair_agent_with_contact_manager(long manager) : contact_manager(manager) {}
	union
	{
		long contact_manager;
		c_physlib_single_contact_owner *owner;
	};
};

#endif

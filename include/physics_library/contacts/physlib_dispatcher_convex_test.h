/* Identifies shape pairs that use the general convex agent by checking which creation function
   the collision dispatcher selected for that order of the two shape types. */

#ifndef PHYSLIB_DISPATCHER_CONVEX_TEST_H
#define PHYSLIB_DISPATCHER_CONVEX_TEST_H

#include "physlib_dispatcher_views.h"

struct s_physlib_pair_test_result
{
	char value;

	s_physlib_pair_test_result(bool result) : value((char)result)
	{
	}
};

typedef void *(__cdecl *t_physlib_pair_create_callback)(long first_side, long second_side, long collision_input, long contact_owner);

/* A view of s_physlib_collision_dispatcher through the table of creation functions for ordered shape pairs. */
struct s_physlib_pair_create_table
{
	char base_factories_and_masks[k_dispatch_handler_offset];
	t_physlib_pair_create_callback functions[k_dispatch_shape_count][k_dispatch_shape_count];
};

/* True if the ordered pair of shape types selects the general convex agent. Both indices run from 0 to 31. */
s_physlib_pair_test_result __cdecl physlib_dispatcher_uses_convex_agent(
	s_physlib_pair_create_table const *dispatcher, long first_type, long second_type);

#endif

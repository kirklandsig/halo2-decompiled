/* The collision dispatcher selects a creation function for each ordered pair of shape types. */

#ifndef HAVOK_DISPATCHER_CONVEX_TEST_H
#define HAVOK_DISPATCHER_CONVEX_TEST_H

struct s_havok_pair_test_result;
struct s_havok_pair_create_table;

/* True if the ordered pair of shape types selects the general convex agent. Both indices run from 0 to 31. */
s_havok_pair_test_result __cdecl havok_dispatcher_uses_convex_agent(
	s_havok_pair_create_table const *dispatcher, long first_type, long second_type);

#endif

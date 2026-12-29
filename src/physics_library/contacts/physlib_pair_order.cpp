// @flags /O2 /GL-
// Collision agents that reverse the body order share this stateless query.

#include "physlib_pair_order.h"

// Reports that the agent reverses the order of the two bodies.
// @retail 0x31bc80
void __stdcall c_physlib_pair_order_query::physlib_pair_agent_is_swapped(bool *result)
{
	*result = true;
}

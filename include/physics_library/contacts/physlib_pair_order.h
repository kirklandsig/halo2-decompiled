/* Collision agents that reverse the body order share this answer. */

#ifndef PHYSLIB_PAIR_ORDER_H
#define PHYSLIB_PAIR_ORDER_H

/* The query always writes true and needs no agent state. */
class c_physlib_pair_order_query
{
public:
	static void __stdcall physlib_pair_agent_is_swapped(bool *result);
};

#endif

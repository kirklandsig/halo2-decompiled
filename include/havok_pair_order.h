/* Collision agents that reverse the body order share this answer. */

#ifndef HAVOK_PAIR_ORDER_H
#define HAVOK_PAIR_ORDER_H

/* The query always writes true and needs no agent state. */
class c_havok_pair_order_query
{
public:
	static void __stdcall havok_pair_agent_is_swapped(bool *result);
};

#endif

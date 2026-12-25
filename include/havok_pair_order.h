#ifndef HAVOK_PAIR_ORDER_H
#define HAVOK_PAIR_ORDER_H
// Agents that swap the bodies before a query share this answer.

// The query always sets the result to true and uses no data of an object.
class c_havok_pair_order_query
{
public:
	static void __stdcall havok_pair_agent_is_swapped(bool *result);
};

#endif

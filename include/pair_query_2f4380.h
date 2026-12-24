#ifndef PAIR_QUERY_2F4380_H
#define PAIR_QUERY_2F4380_H
#include "pair_agent_allocation.h"
#include "reference_base_318970.h"

// A pair agent returns its sized allocation with tag 0x1a.
class c_havok_pair_agent_base : public c_havok_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x1a, s_havok_pair_agent_block, havok_pair_agent_free_block)
	c_havok_pair_agent_base() {}
	explicit c_havok_pair_agent_base(e_havok_preserve_reference_count keep) : c_havok_reference_base(keep) {}
};
class c_havok_pair_cast_agent : public c_havok_pair_agent_base
{
public:
	c_havok_pair_cast_agent() : c_havok_pair_agent_base(count_untouched) {}
	void function_2dae30(void const *a, void const *b, void const *input);
	void havok_pair_agent_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
	void havok_convex_multiray_agent_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
};

class c_havok_single_contact_owner;

// Stored by the factory before the concrete agent installs its table.
class c_valued_pair_query : public c_havok_pair_cast_agent
{
public:
	explicit c_valued_pair_query(long value) : contact_manager(value) {}
	union { long contact_manager; c_havok_single_contact_owner *owner; };
};
#endif

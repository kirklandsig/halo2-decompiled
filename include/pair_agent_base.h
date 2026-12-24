// Havok (third-party physics library): the bases of the pair agents, the objects kept for two shapes that may
// touch.

#ifndef PAIR_AGENT_BASE_H
#define PAIR_AGENT_BASE_H
#include "pair_agent_allocation.h"
#include "havok_reference_base.h"

// The base of every pair agent: a reference-counted object whose memory has the usage tag 0x1a.
class c_havok_pair_agent_base : public c_havok_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x1a, s_havok_pair_agent_block, havok_pair_agent_free_block)
	c_havok_pair_agent_base() {}
	explicit c_havok_pair_agent_base(e_havok_preserve_reference_count keep) : c_havok_reference_base(keep) {}
};

// Adds the queries that sweep one shape of the pair along a line. The constructor leaves the reference
// count as it is. callback_ignore_three_arguments does nothing; agents without a filter to update use it.
class c_havok_pair_cast_agent : public c_havok_pair_agent_base
{
public:
	c_havok_pair_cast_agent() : c_havok_pair_agent_base(count_untouched) {}
	void callback_ignore_three_arguments(void const *a, void const *b, void const *input);
	void havok_pair_agent_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
	void havok_convex_multiray_agent_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
};

class c_havok_single_contact_owner;

// A pair agent that keeps the contact manager of its pair. contact_manager and owner are the same value.
class c_valued_pair_query : public c_havok_pair_cast_agent
{
public:
	explicit c_valued_pair_query(long value) : contact_manager(value) {}
	union { long contact_manager; c_havok_single_contact_owner *owner; };
};
#endif

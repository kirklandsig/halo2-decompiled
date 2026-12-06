#ifndef PAIR_QUERY_2F4380_H
#define PAIR_QUERY_2F4380_H
#include "pair_agent_allocation.h"
#include "reference_base_318970.h"

// A pair agent returns its sized allocation with tag 0x1a.
class class_2f4380 : public reference_base_318970
{
public:
	PAIR_AGENT_ALLOCATION()
	class_2f4380() {}
	explicit class_2f4380(count_untouched_318970 keep) : reference_base_318970(keep) {}
};
class class_2fec10 : public class_2f4380
{
public:
	class_2fec10() : class_2f4380(count_untouched) {}
	void function_2dae30(void const *a, void const *b, void const *input);
	void function_2fec10(void const *a, void const *b, void const *input, void *collector, void *second_collector);
	void function_2f9530(void const *a, void const *b, void const *input, void *collector, void *second_collector);
};

class contact_owner_2f0100;

// Stored by the factory before the concrete agent installs its table.
class c_valued_pair_query : public class_2fec10
{
public:
	explicit c_valued_pair_query(long value) : field_8(value) {}
	union { long field_8; contact_owner_2f0100 *owner; };
};
#endif

#ifndef BOUNDED_PAIR_QUERIES_H
#define BOUNDED_PAIR_QUERIES_H
#include "bounded_2e9530.h"
#include "pair_symmetry.h"
#include "pair_agents_2eab70.h"
#include <stddef.h>

// The list used by the collision methods starts at +0xc in the bounded agent.
typedef char assert_bounded_pair_entries[(offsetof(bounded_2e9530, elements) == offsetof(agent_list_2ea410, entries)) ? 1 : -1];
typedef char assert_bounded_pair_count[(offsetof(bounded_2e9530, elements) + offsetof(array_2e9530, size) == offsetof(agent_list_2ea410, entry_count)) ? 1 : -1];
typedef char assert_bounded_pair_element[(sizeof(element_2e9530) == sizeof(agent_entry_2ea410)) ? 1 : -1];

// Query and update the child agents retained for the bounded shape.
class __declspec(novtable) c_bounded_pair_queries : public bounded_2e9530
{
public:
	c_bounded_pair_queries(long value) : bounded_2e9530(value) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((class_2eab70 *)this)->function_2eab70(a, b, input, collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((class_2ea830 *)this)->function_2ea830(a, b, input, collector);
	}
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((class_2ea530 *)this)->function_2ea530(a, b, input, collector, start);
	}
	virtual void process_collision(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		((class_2ea410 *)this)->function_2ea410(a, b, input, collector);
	}
	virtual void cleanup() { function_2e90b0(); }
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, context_2e9210 const *context)
	{
		function_2e9210((typed_2e9210 **)a, (description_2e9210 const *)b, context);
	}
};
class derived_2eb4e0 : public c_bounded_pair_queries
{
public:
	derived_2eb4e0(long value_) : c_bounded_pair_queries(value_) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_collision(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector);
	virtual void is_symmetric(bool *result) { query_31bc80::function_31bc80(result); }
	virtual void update_filter(void const *a, void const *b, context_2e9210 const *context)
	{
		function_2e9680((description_2e9210 const *)a, (typed_2e9210 **)b, context);
	}

protected:
	void function_2eab70(void const *a, void const *b, void const *input, void *collector) { c_bounded_pair_queries::get_penetrations(a, b, input, collector); }
	void function_2ea830(void const *a, void const *b, void const *input, void *collector) { c_bounded_pair_queries::get_closest_points(a, b, input, collector); }
	void function_2ea530(void const *a, void const *b, void const *input, void *collector, void *start) { c_bounded_pair_queries::linear_cast(a, b, input, collector, start); }
	void function_2ea410(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector) { c_bounded_pair_queries::process_collision(a, b, input, collector); }
};
// the kind made otherwise
class class_412b28 : public derived_2eb4e0
{
public:
	class_412b28(long value_) : derived_2eb4e0(value_) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start);
};

// A reversed bounded pair dispatches through the wrapped shape for filter updates.
class __declspec(novtable) c_reversed_bounded_wrapper : public derived_2eb4e0
{
public:
	c_reversed_bounded_wrapper(long value) : derived_2eb4e0(value) {}
	virtual void update_filter(void const *a, void const *b, context_2e9210 const *context)
	{
		function_2f9e40((description_2e9210 const *)a, (typed_2e9210 **)b, context);
	}
};
#endif

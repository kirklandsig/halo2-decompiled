#ifndef BOUNDED_PAIR_QUERIES_H
#define BOUNDED_PAIR_QUERIES_H
#include "havok_bounded_pair_agent.h"
#include "pair_symmetry.h"
#include "havok_agent_queries.h"
#include <stddef.h>

// The list used by the collision methods starts at +0xc in the bounded agent.
typedef char assert_bounded_pair_entries[(offsetof(c_havok_bounded_pair_agent, elements) == offsetof(c_havok_part_agent_list, entries)) ? 1 : -1];
typedef char assert_bounded_pair_count[(offsetof(c_havok_bounded_pair_agent, elements) + offsetof(s_havok_child_agent_array, size) == offsetof(c_havok_part_agent_list, entry_count)) ? 1 : -1];
typedef char assert_bounded_pair_element[(sizeof(s_havok_child_agent_entry) == sizeof(s_havok_part_agent_entry)) ? 1 : -1];

// Query and update the child agents retained for the bounded shape.
class __declspec(novtable) c_bounded_pair_queries : public c_havok_bounded_pair_agent
{
public:
	c_bounded_pair_queries(long value) : c_havok_bounded_pair_agent(value) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_tree_penetration_query *)this)->havok_tree_agent_penetrations(a, b, input, collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_tree_closest_points *)this)->havok_tree_agent_closest_points(a, b, input, collector);
	}
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((c_havok_tree_linear_cast *)this)->havok_tree_agent_linear_cast(a, b, input, collector, start);
	}
	virtual void process_collision(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		((c_havok_tree_contact_view *)this)->havok_tree_agent_collect_contacts(a, b, input, collector);
	}
	virtual void cleanup() { havok_tree_agent_cleanup(); }
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(s_havok_tree_body_view const *a, s_havok_tree_type_view **b, s_havok_tree_filter_context const *context)
	{
		havok_tree_agent_update_filter((s_havok_tree_type_view **)a, (s_havok_tree_body_view const *)b, context);
	}
};
class c_havok_reversed_bounded_agent : public c_bounded_pair_queries
{
public:
	c_havok_reversed_bounded_agent(long value_) : c_bounded_pair_queries(value_) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_collision(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
	virtual void is_symmetric(bool *result) { c_havok_pair_symmetry_query::havok_pair_agent_is_symmetric(result); }
	virtual void update_filter(s_havok_tree_body_view const *a, s_havok_tree_type_view **b, s_havok_tree_filter_context const *context);

protected:
	void havok_tree_agent_penetrations(void const *a, void const *b, void const *input, void *collector) { c_bounded_pair_queries::get_penetrations(a, b, input, collector); }
	void havok_tree_agent_closest_points(void const *a, void const *b, void const *input, void *collector) { c_bounded_pair_queries::get_closest_points(a, b, input, collector); }
	void havok_tree_agent_linear_cast(void const *a, void const *b, void const *input, void *collector, void *start) { c_bounded_pair_queries::linear_cast(a, b, input, collector, start); }
	void havok_tree_agent_collect_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector) { c_bounded_pair_queries::process_collision(a, b, input, collector); }
};
// the kind made otherwise
class c_havok_mopp_pair_agent_swapped : public c_havok_reversed_bounded_agent
{
public:
	c_havok_mopp_pair_agent_swapped(long value_) : c_havok_reversed_bounded_agent(value_) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start);
};

// A reversed bounded pair dispatches through the wrapped shape for filter updates.
class __declspec(novtable) c_reversed_bounded_wrapper : public c_havok_reversed_bounded_agent
{
public:
	c_reversed_bounded_wrapper(long value) : c_havok_reversed_bounded_agent(value) {}
	virtual void update_filter(s_havok_tree_body_view const *a, s_havok_tree_type_view **b, s_havok_tree_filter_context const *context)
	{
		havok_reversed_welder_update_filter(a, b, context);
	}
};
#endif

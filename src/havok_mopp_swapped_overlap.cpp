// @flags /O2 /GL- /GX
// These adapters handle reversed body order for MOPP overlap tests and for
// collision agents that query a transformed child shape.
#include "havok_agent_queries.h"
#include "havok_transform_agent.h"
#include "havok_pair_order.h"
#include "layout_checks.h"
#include "havok_reversed_collectors.h"
#include "havok_mopp_swapped_overlap.h"
#include "havok_tree_overlap.h"

// Search the first body's tree and return each overlapping pair in the caller's order.
// The reversing collector ignores the caller's stop flag.
// @retail 0x2eb5b0
void __cdecl havok_mopp_query_penetrations_swapped(void const *mopp_body, void const *other_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector reversed_collector(collector);
	havok_tree_query_penetrations(other_body, mopp_body, input, &reversed_collector);
}

struct s_havok_transform_query_side;
struct s_havok_transform_contact_array;
struct s_havok_swapped_cast_query;
class c_havok_typed_shape_view;

class c_havok_transform_agent_view
{
public:
	void havok_transform_agent_collect_contacts_swapped(long other, s_havok_transform_query_side const *description, long input, s_havok_transform_contact_array **hits);
};

class c_havok_transform_agent_swapped_view : public c_havok_transform_agent_view
{
public:
	void havok_transform_agent_linear_cast_swapped(c_havok_typed_shape_view **other, s_havok_transform_query_side const *description,
		s_havok_swapped_cast_query const *query, void *collector, void *start);
};

class c_havok_releasable_child;
class c_havok_single_child_owner
{
public:
	virtual void slot0(int flags) = 0;
	long field_4;
	long field_8;
	c_havok_releasable_child *object;
	void havok_transform_agent_cleanup();
};

// Cleanup releases the stored child through the single-child owner, then deletes the agent.
// Both views must agree on the child's offset.
CHECK_LAYOUT(offsetof(c_havok_transform_agent_swapped, child_agent) ==
	offsetof(c_havok_single_child_owner, object));

void c_havok_transform_agent_swapped::get_penetrations(void const *other_body, void const *wrapped_body, void const *input, void *collector)
{
	((c_havok_transform_overlap_view *)this)->havok_transform_agent_penetrations_swapped(
		other_body, wrapped_body, input, collector);
}

void c_havok_transform_agent_swapped::get_closest_points(void const *other_body, void const *wrapped_body, void const *input, void *collector)
{
	((c_havok_transform_distance_view *)this)->havok_transform_agent_closest_points_swapped(
		other_body, wrapped_body, input, collector);
}

void c_havok_transform_agent_swapped::cast_pair(void const *other_body, void const *wrapped_body, void const *input, void *collector, void *start_collector)
{
	((c_havok_transform_agent_swapped_view *)this)->havok_transform_agent_linear_cast_swapped(
		(c_havok_typed_shape_view **)other_body, (s_havok_transform_query_side const *)wrapped_body,
		(s_havok_swapped_cast_query const *)input, collector, start_collector);
}

void c_havok_transform_agent_swapped::process_contacts(void const *other_body, void const *wrapped_body, void const *input, void *hits)
{
	((c_havok_transform_agent_view *)this)->havok_transform_agent_collect_contacts_swapped(
		(long)other_body, (s_havok_transform_query_side const *)wrapped_body,
		(long)input, (s_havok_transform_contact_array **)hits);
}

void c_havok_transform_agent_swapped::cleanup()
{
	((c_havok_single_child_owner *)this)->havok_transform_agent_cleanup();
}

void c_havok_transform_agent_swapped::is_swapped(bool *result)
{
	c_havok_pair_order_query::havok_pair_agent_is_swapped(result);
}

void c_havok_transform_agent_swapped::update_filter(void const *other_body, void const *wrapped_body, void *input)
{
	((c_havok_transform_filter_view *)this)->havok_transform_agent_update_filter_swapped(other_body, wrapped_body, input);
}

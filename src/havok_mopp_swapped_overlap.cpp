// @flags /O2 /GL- /GX
// These adapters handle reversed body order for MOPP overlap tests and for
// collision agents that query a transformed child shape.
// A MOPP stores a collision tree as a sequence of commands.
#include "havok_agent_queries.h"
#include "havok_transform_agent.h"
#include "havok_pair_order.h"
#include "havok_reversed_collectors.h"
#include "havok_mopp_swapped_overlap.h"
#include "havok_tree_overlap.h"

// Search the first body's tree and report each overlapping pair to the collector in the caller's order.
// The reversing collector ignores the caller's stop flag.
// @retail 0x2eb5b0
void __cdecl havok_mopp_query_penetrations_swapped(void const *mopp_body, void const *other_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector reversed_collector(collector);
	havok_tree_query_penetrations(other_body, mopp_body, input, &reversed_collector);
}

// The methods from here on belong to the transform agent for pairs with the transform shape second.
// Each one only forwards to the function that does the work. Each cast of this selects the view class
// that declares that function. All these views find the child agent at the same offset.
// cleanup calls the same function as the ordinary agent. is_swapped writes true.
void c_havok_transform_agent_swapped::get_penetrations(void const *other_body, void const *transform_body, void const *input, void *collector)
{
	((c_havok_transform_overlap_view *)this)->havok_transform_agent_penetrations_swapped(
		other_body, transform_body, input, collector);
}

void c_havok_transform_agent_swapped::get_closest_points(void const *other_body, void const *transform_body, void const *input, void *collector)
{
	((c_havok_transform_distance_view *)this)->havok_transform_agent_closest_points_swapped(
		other_body, transform_body, input, collector);
}

void c_havok_transform_agent_swapped::cast_pair(void const *other_body, void const *transform_body, void const *input, void *collector, void *start_collector)
{
	((c_havok_transform_agent_swapped_view *)this)->havok_transform_agent_linear_cast_swapped(
		(c_havok_typed_shape_view **)other_body, (s_havok_transform_query_side const *)transform_body,
		(s_havok_swapped_cast_query const *)input, collector, start_collector);
}

void c_havok_transform_agent_swapped::process_contacts(void const *other_body, void const *transform_body, void const *input, void *hits)
{
	((c_havok_transform_agent_view *)this)->havok_transform_agent_collect_contacts_swapped(
		(long)other_body, (s_havok_transform_query_side const *)transform_body,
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

void c_havok_transform_agent_swapped::update_filter(void const *other_body, void const *transform_body, void *input)
{
	((c_havok_transform_filter_view *)this)->havok_transform_agent_update_filter_swapped(other_body, transform_body, input);
}

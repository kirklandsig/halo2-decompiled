// @flags /O2 /GL- /GX
// These adapters handle reversed body order for MOPP overlap tests and for
// collision agents that query a transformed child shape.
#include "havok_agent_queries.h"
#include "havok_transform_agent.h"
#include "pair_symmetry.h"
#include <stddef.h>
#include "havok_reversed_collectors.h"

void __cdecl havok_tree_query_penetrations(void const *a, void const *b, void const *input, void *collector);

// Search the first body's tree and return each overlapping pair in the caller's order.
// @retail 0x2eb5b0
void __cdecl havok_mopp_query_penetrations_swapped(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	havok_tree_query_penetrations(b, a, input, &swapped);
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

// Cleanup reads the stored child through the single-child owner. Both views must agree on its offset.
typedef char assert_pair_child_offset[(offsetof(c_havok_transform_agent_swapped, result) ==
	offsetof(c_havok_single_child_owner, object)) ? 1 : -1];

void c_havok_transform_agent_swapped::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_transform_overlap_view *)this)->havok_transform_agent_penetrations_swapped(a, b, input, collector);
}

void c_havok_transform_agent_swapped::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_transform_distance_view *)this)->havok_transform_agent_closest_points_swapped(a, b, input, collector);
}

void c_havok_transform_agent_swapped::cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
{
	((c_havok_transform_agent_swapped_view *)this)->havok_transform_agent_linear_cast_swapped((c_havok_typed_shape_view **)a, (s_havok_transform_query_side const *)b,
		(s_havok_swapped_cast_query const *)input, collector, start);
}

void c_havok_transform_agent_swapped::process_contacts(void const *a, void const *b, void const *input, void *hits)
{
	((c_havok_transform_agent_view *)this)->havok_transform_agent_collect_contacts_swapped((long)a, (s_havok_transform_query_side const *)b, (long)input, (s_havok_transform_contact_array **)hits);
}

void c_havok_transform_agent_swapped::cleanup()
{
	((c_havok_single_child_owner *)this)->havok_transform_agent_cleanup();
}

void c_havok_transform_agent_swapped::is_symmetric(bool *result)
{
	c_havok_pair_symmetry_query::havok_pair_agent_is_symmetric(result);
}

void c_havok_transform_agent_swapped::update_filter(void const *a, void const *b, void *input)
{
	((c_havok_transform_filter_view *)this)->havok_transform_agent_update_filter_swapped(a, b, input);
}

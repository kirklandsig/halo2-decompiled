// @flags /O2 /GL- /GX
// The contact welder tests a wrapped tree for overlaps when the caller supplies the tree first.
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_wrapped_shape_queries.h"
#include "physlib_welder_reverse_overlaps.h"
#include "physlib_tree_overlap.h"

// Tests the wrapped tree for overlaps and reports each pair with the tree part as the first body.
// The query takes the unwrapped tree second, with the wrapper's key and placement.
// The caller's stop flag does not reach the tree query.
// @retail 0x2f98d0
void __cdecl physlib_welder_reverse_penetrations(void const *wrapped_body, void const *other_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	s_physlib_child_shape_wrapper const *wrapper = (s_physlib_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_physlib_child_query_body child(side, placement, wrapper);
	physlib_tree_query_penetrations(other_body, &child, input, &swapped);
}

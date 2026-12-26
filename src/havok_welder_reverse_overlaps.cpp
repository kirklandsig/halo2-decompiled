// @flags /O2 /GL- /GX
// The contact welder tests a wrapped tree for overlaps when the caller supplies the tree first.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_welder_reverse_overlaps.h"
#include "havok_tree_overlap.h"

// Tests the wrapped tree for overlap with the other body and reports each overlapping tree part first.
// The query takes the unwrapped tree second, with the wrapper's key and placement.
// The caller's stop flag does not reach the tree query.
// @retail 0x2f98d0
void __cdecl havok_welder_reverse_penetrations(void const *wrapped_body, void const *other_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)wrapped_body;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child(side, placement, wrapper);
	havok_tree_query_penetrations(other_body, &child, input, &swapped);
}

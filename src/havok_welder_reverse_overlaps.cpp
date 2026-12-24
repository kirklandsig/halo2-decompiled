// @flags /O2 /GL- /GX
// The contact welder tests a wrapped tree for overlaps when the caller supplies the tree first.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_wrapped_shape_queries.h"

void __cdecl havok_tree_query_penetrations(void const *a, void const *b, void const *input, void *collector);

// The tree query expects the unwrapped tree second. The child keeps the wrapper's key and placement,
// and the collector restores the caller's body order for each overlapping pair.
// @retail 0x2f98d0
void __cdecl havok_welder_reverse_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)a;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child(side, placement, wrapper);
	havok_tree_query_penetrations(b, &child, input, &swapped);
}

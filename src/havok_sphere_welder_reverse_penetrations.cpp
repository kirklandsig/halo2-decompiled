// @flags /O2 /GL- /GX
// The sphere welder tests the sphere against the wrapped collection's child tree.
// The collector returns each overlapping pair with the collection side first.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_wrapped_shape_queries.h"

void __cdecl havok_tree_query_penetrations(void const *a, void const *b, void const *input, void *collector);

// @retail 0x2fac70
void __cdecl havok_sphere_welder_reverse_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)a;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child(side, placement, wrapper);
	havok_tree_query_penetrations(b, &child, input, &swapped);
}

// @flags /O2 /GL- /GX
// Havok (third-party physics library): queries between the two sides of a
// pair passed on to the function that runs them, with the sides changed.
#include "pair_agents_2eab70.h"
#include "side_swap_collectors_2eb1d0.h"
#include "child_query_2f9950.h"

void __cdecl havok_tree_query_penetrations(void const *a, void const *b, void const *input, void *collector);

// the query with the two sides the other way round and the first side replaced by the child of the shape that wraps it, its pairs passed on swapped back
// @retail 0x2fac70
void __cdecl havok_sphere_welder_reverse_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	swapped_collector_2eb1d0 swapped(collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)a;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child(side, placement, wrapper);
	havok_tree_query_penetrations(b, &child, input, &swapped);
}

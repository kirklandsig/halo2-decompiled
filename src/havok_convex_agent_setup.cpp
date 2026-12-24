// @flags /O2 /GL- /GX
// Havok (third-party physics library): the object kept for a pair of convex
// shapes: the second's frame against the first's, and the pair's search
// state started from it, with the triangle's own start when the second shape
// is a triangle.
#include "convex_pair_2ee2e0.h"

// Retains the search state, separating direction, distance and up to four contacts for two convex shapes.
// @retail 0x2ee2e0
c_havok_convex_pair_agent::c_havok_convex_pair_agent(s_havok_transform_agent_side const *first, s_havok_transform_agent_side const *second, long arg_3) :
	c_valued_pair_query(arg_3)
{
	s_havok_transform_wrapper_view const *first_shape = first->shape;
	s_havok_transform_wrapper_view const *second_shape = second->shape;
	c_query_transform transform;
	transform.inverse_product((c_query_transform const *)&first->placement->transform, (c_query_transform const *)&second->placement->transform);
	if (((c_havok_transform_type_view *)second_shape)->type() == 5)
	{
		state.havok_convex_start_triangle_search((c_havok_pair_support_shape const *)first_shape, (s_havok_pair_search_triangle const *)second_shape, &transform);
	}
	else
	{
		state.start((c_havok_pair_support_shape const *)first_shape, (c_havok_pair_support_shape const *)second_shape, &transform);
	}
	long &field_18_ref = contact_count;
	field_18_ref = 0;
	separation_distance = -1.0f;
}

void c_havok_convex_pair_agent::cast_pair(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	havok_pair_agent_linear_cast(a, b, input, collector, second_collector);
}

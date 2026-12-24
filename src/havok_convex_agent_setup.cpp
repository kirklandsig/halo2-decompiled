// @flags /O2 /GL- /GX
// Havok (third-party physics library): the object kept for a pair of convex
// shapes: the second's frame against the first's, and the pair's search
// state started from it, with the triangle's own start when the second shape
// is a triangle.
#include "convex_pair_2ee2e0.h"

// @retail 0x2ee2e0
convex_pair_2ee2e0::convex_pair_2ee2e0(description_2ed170 const *first, description_2ed170 const *second, long arg_3) :
	c_valued_pair_query(arg_3)
{
	shape_2ed170 const *first_shape = first->shape;
	shape_2ed170 const *second_shape = second->shape;
	c_query_transform transform;
	transform.inverse_product((c_query_transform const *)&first->placement->transform, (c_query_transform const *)&second->placement->transform);
	if (((typed_2ed170 *)second_shape)->type() == 5)
	{
		state.function_2ff0c0((convex_2fefd0 const *)first_shape, (triangle_2ff0c0 const *)second_shape, &transform);
	}
	else
	{
		state.start((convex_2fefd0 const *)first_shape, (convex_2fefd0 const *)second_shape, &transform);
	}
	long &field_18_ref = field_18;
	field_18_ref = 0;
	field_2c = -1.0f;
}

void convex_pair_2ee2e0::cast_pair(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	function_2fec10(a, b, input, collector, second_collector);
}

// @flags /O2 /GL-
// A convex shape's reach along a unit direction is the projection of its support vertex
// (the vertex farthest along the direction) plus its radius.

#include "convex_shape_queries.h"
#include "physlib_shuffle_orders.h"

// @retail 0x2df0b0
float c_physlib_convex_reach_view::reach(__m128 const *direction) const
{
	__m128 vertex;
	support(direction, &vertex);
	__m128 product = _mm_mul_ps(vertex, *direction);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product)));
	return dot + radius;
}

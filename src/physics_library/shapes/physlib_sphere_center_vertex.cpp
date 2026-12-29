// @flags /O2 /GL-
// A sphere has one vertex at its local origin. The fourth component stores its radius.
#include "physlib_tag_shape_queries.h"

#include <xmmintrin.h>

// @retail 0x2defb0
__m128 *c_physlib_sphere_vertex_source::physlib_sphere_get_vertices(__m128 *out) const
{
	__m128 value;
	value.m128_f32[3] = radius;
	value.m128_f32[0] = 0.0f;
	value.m128_f32[1] = 0.0f;
	value.m128_f32[2] = 0.0f;
	*out = value;
	return out;
}

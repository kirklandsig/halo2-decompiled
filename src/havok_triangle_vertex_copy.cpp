// @flags /O2 /GL-
// Havok (third-party physics library): a triangle's three vertices, each
// carrying the radius in w.
#include "triangle_shape.h"

// @retail 0x2fcc40
__m128 *c_triangle_shape::get_vertices(__m128 *out) const
{
	out[0] = vertices[0];
	out[0].m128_f32[3] = radius;
	out[1] = vertices[1];
	__m128 *next = out + 1;
	next->m128_f32[3] = radius;
	next++;
	*next = vertices[2];
	next->m128_f32[3] = radius;
	return out;
}

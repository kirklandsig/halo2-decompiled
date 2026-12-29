// @flags /O2 /GL-
// The physics library copies the triangle's three local corners into the caller's vertex array.
// Each copy carries the collision radius in its fourth component (w).
#include "triangle_shape.h"

// @retail 0x2fcc40
__m128 *c_triangle_shape::get_vertices(__m128 *out) const
{
	out[0] = corners[0];
	out[0].m128_f32[3] = radius;
	out[1] = corners[1];
	__m128 *next = out + 1;
	next->m128_f32[3] = radius;
	next++;
	*next = corners[2];
	next->m128_f32[3] = radius;
	return out;
}

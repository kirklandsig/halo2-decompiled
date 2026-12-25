/* Barycentric weights locate a point's projection on a triangle's plane. */

#ifndef HAVOK_TRIANGLE_COORDINATES_H
#define HAVOK_TRIANGLE_COORDINATES_H

#include <xmmintrin.h>

/* The weights correspond to a, b and c in order. They can be negative when the projection falls outside
   the triangle. A triangle with no area uses its longest edge. If all three vertices coincide, all
   three weights are zero. */
void __cdecl havok_triangle_get_barycentric_weights(
	__m128 const *point, __m128 const *a, __m128 const *b, __m128 const *c, float *weights);

#endif

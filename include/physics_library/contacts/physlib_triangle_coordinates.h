/* Barycentric weights locate a point's projection on a triangle's plane. */

#ifndef PHYSLIB_TRIANGLE_COORDINATES_H
#define PHYSLIB_TRIANGLE_COORDINATES_H

#include <xmmintrin.h>

/* Writes three weights that give the point's projection onto the triangle's plane as a weighted
   sum of the corners. The weights follow the corner order. A projection outside the triangle
   can give negative weights.
   A triangle with no area uses the line through its longest edge, without clamping to the endpoints.
   If all three corners coincide, all three weights are zero. */
void __cdecl physlib_triangle_get_barycentric_weights(
	__m128 const *point, __m128 const *corner_a, __m128 const *corner_b, __m128 const *corner_c, float *weights);

#endif

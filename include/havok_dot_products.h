/* Havok computes dot products in three dimensions. The sum ends up in the first lane,
   where the triangle tests can check its sign without storing it. */

#ifndef HAVOK_DOT_PRODUCTS_H
#define HAVOK_DOT_PRODUCTS_H

#include <xmmintrin.h>
#include "havok_matrix_compare.h"

/* _mm_movemask_ps puts the sign of the first lane in bit zero, including for negative zero. */
enum { k_first_lane_sign_mask = 1 };

/* Returns the dot product of the x, y and z components. */
__forceinline float havok_vector_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_y), product)));
	return result;
}

/* Stores the dot product of the first three components of a and b in *result.
   Some functions need this form to match the original's code. */
__forceinline void havok_vector_store_dot3(float *result, __m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	_mm_store_ss(result, _mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_y), product)));
}

#endif

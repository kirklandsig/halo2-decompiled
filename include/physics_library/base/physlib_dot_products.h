/* Dot products of the x, y and z components of two vectors. Both functions store the sum as a float.
   The convex search and the triangle tests also make sums of their own. They keep those in the first lane of a vector
   and check the sign there with k_first_lane_sign_mask, without storing the sum. */

#ifndef PHYSLIB_DOT_PRODUCTS_H
#define PHYSLIB_DOT_PRODUCTS_H

#include <xmmintrin.h>
#include "physlib_matrix_compare.h"

/* _mm_movemask_ps puts the sign of the first lane in bit zero, including for negative zero. */
enum { k_first_lane_sign_mask = 1 };

/* Returns the dot product of the x, y and z components. */
__forceinline float physlib_vector_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	return result;
}

/* Stores the dot product of the first three components of a and b in *result.
   Some functions need this form to match the original's code. */
__forceinline void physlib_vector_store_dot3(float *result, __m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	_mm_store_ss(result, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
}

#endif

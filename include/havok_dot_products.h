/* The dot product of the first three components of two vectors of the physics library. */

#ifndef HAVOK_DOT_PRODUCTS_H
#define HAVOK_DOT_PRODUCTS_H

#include <xmmintrin.h>

__forceinline float havok_vector_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

/* Stores the dot product of the first three components of a and b in *result.
   Some functions need this form to match the original's code. */
__forceinline void havok_vector_store_dot3(float *result, __m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	_mm_store_ss(result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
}

#endif

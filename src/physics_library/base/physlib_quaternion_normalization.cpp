// @flags /O2 /arch:SSE /Gr
// The physics library scales all four components of a rotation quaternion to give it unit length.

#include "base_definitions.h"
#include "physlib_quaternions.h"
#include "physlib_matrix_compare.h"
#include <xmmintrin.h>

// Scales the quaternion in place to give it unit length. One Newton step refines the estimate
// of the reciprocal length before it scales all four components. The input must be nonzero.
// @retail 0x1d8d60
void s_physlib_rotation_quaternion::physlib_quaternion_normalize()
{
	__m128 original = components;
	__m128 squares = _mm_mul_ps(original, original);
	// Swapping halves pairs x with z and y with w. Swapping adjacent lanes then adds the two sums.
	__m128 length_squared = _mm_add_ps(_mm_shuffle_ps(squares, squares, _MM_SHUFFLE(1, 0, 3, 2)), squares);
	length_squared = _mm_add_ps(length_squared, _mm_shuffle_ps(length_squared, length_squared, _MM_SHUFFLE(2, 3, 0, 1)));
	__m128 estimate = _mm_rsqrt_ss(length_squared);
	__m128 scaled_length_squared = _mm_mul_ss(_mm_mul_ss(length_squared, estimate), estimate);
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f), scaled_length_squared);
	__m128 inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction);
	components = _mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, k_physlib_splat_x), original);
}

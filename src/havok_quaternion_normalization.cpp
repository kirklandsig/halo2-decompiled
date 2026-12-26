// @flags /O2 /arch:SSE /Gr
// Havok scales all four components of a rotation quaternion to give it unit length.

#include "base_definitions.h"
#include "havok_quaternions.h"
#include <xmmintrin.h>

// Scales the quaternion in place to give it unit length. One Newton step refines the estimate
// of the reciprocal length before it scales all four components.
// @retail 0x1d8d60
void s_havok_rotation_quaternion::havok_quaternion_normalize()
{
	__m128 original = components;
	__m128 squares = _mm_mul_ps(original, original);
	__m128 length_squared = _mm_add_ps(_mm_shuffle_ps(squares, squares, 0x4e), squares);
	length_squared = _mm_add_ps(length_squared, _mm_shuffle_ps(length_squared, length_squared, 0xb1));
	__m128 estimate = _mm_rsqrt_ss(length_squared);
	__m128 scaled_length_squared = _mm_mul_ss(_mm_mul_ss(length_squared, estimate), estimate);
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f), scaled_length_squared);
	__m128 inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction);
	components = _mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, 0), original);
}

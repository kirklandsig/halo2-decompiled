// @flags /O2 /GL-
// Havok uses quaternions to find the rotation between two orientations, extract its axis
// and rotate vectors.
#include "havok_quaternions.h"
#include "havok_joint_solver.h"
#include "havok_matrix_compare.h"

#include <xmmintrin.h>

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[k_havok_matrix_lane_count];
#define havok_quaternion_sign_mask g_havok_vector_sign_mask

enum { k_havok_quaternion_scalar_lane = 3 };

// Copies the scalar to all four lanes so it scales every component of a vector.
inline __m128 havok_vector_from_one_number(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_havok_splat_x);
}

// Stores the rotation from the current orientation to the target for two unit quaternions.
// It multiplies target by the conjugate of current. The scalar part is the four-component dot product of target and current.
// The destination must be separate from both inputs.
// @retail 0x2db630
void s_havok_quaternion::havok_quaternion_get_difference(
	s_havok_quaternion const &target, s_havok_quaternion const &current)
{
	v = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(current.v, current.v, k_joint_shuffle_yzx), _mm_shuffle_ps(target.v, target.v, k_joint_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(current.v, current.v, k_joint_shuffle_zxy), _mm_shuffle_ps(target.v, target.v, k_joint_shuffle_yzx)));
	v = _mm_add_ps(v, _mm_mul_ps(havok_vector_from_one_number(-target.v.m128_f32[k_havok_quaternion_scalar_lane]), current.v));
	v = _mm_add_ps(v, _mm_mul_ps(havok_vector_from_one_number(current.v.m128_f32[k_havok_quaternion_scalar_lane]), target.v));
	__m128 const product = _mm_mul_ps(target.v, current.v);
	// Swapping halves adds the x and z products and the y and w products. Swapping neighbours combines the sums.
	__m128 sum = _mm_add_ps(_mm_shuffle_ps(product, product, _MM_SHUFFLE(1, 0, 3, 2)), product);
	sum = _mm_add_ps(sum, _mm_shuffle_ps(sum, sum, _MM_SHUFFLE(2, 3, 0, 1)));
	float scalar;
	_mm_store_ss(&scalar, sum);
	v.m128_f32[k_havok_quaternion_scalar_lane] = scalar;
}

// Extracts the unit axis of the shorter rotation. The vector part must have nonzero length.
// Its inverse length scales all four components, and a negative scalar reverses all four signs.
// The body drive skips this call for a negligible turn.
// @retail 0x2db6f0
void s_havok_quaternion::havok_quaternion_get_axis(s_havok_quaternion &out) const
{
	out.v = v;
	__m128 const value = out.v;
	__m128 const squares = _mm_mul_ps(value, value);
	__m128 const sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_havok_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_havok_splat_y), squares));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	out.v = _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_havok_splat_x), out.v);
	if (v.m128_f32[k_havok_quaternion_scalar_lane] < 0.0f)
	{
		out.v = _mm_xor_ps(out.v, *(__m128 const *)havok_quaternion_sign_mask);
	}
}

// Rotates the input vector v by a unit quaternion and stores the result here.
// With vector part q and scalar part w, the result is
// (2w^2 - 1) v + 2 (q . v) q + 2 w (q x v).
// @retail 0x2db7a0
void s_havok_quaternion_rotated_vector::havok_quaternion_rotate_vector(s_havok_quaternion const &rotation, s_havok_quaternion_rotated_vector const &vector)
{
	__m128 const input_vector = vector.v;
	float const w = rotation.v.m128_f32[k_havok_quaternion_scalar_lane];
#if GAME_BUILD
	/* The PC version evaluates the factor in double precision to match the original rounding
	   to float only after the subtraction. */
	v = _mm_mul_ps(havok_vector_from_one_number((float)((double)w * w * 2.0 - 1.0)), input_vector);
#else
	v = _mm_mul_ps(havok_vector_from_one_number(w * w * 2.0f - 1.0f), input_vector);
#endif

	// The vector part retains the sine of the half angle as its length.
	__m128 vector_part = rotation.v;
	vector_part.m128_f32[k_havok_quaternion_scalar_lane] = 0.0f;
	__m128 const product = _mm_mul_ps(vector_part, input_vector);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_y), product)));
	__m128 const cross = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(vector_part, vector_part, k_joint_shuffle_yzx),
			_mm_shuffle_ps(input_vector, input_vector, k_joint_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(vector_part, vector_part, k_joint_shuffle_zxy),
			_mm_shuffle_ps(input_vector, input_vector, k_joint_shuffle_yzx)));
	v = _mm_add_ps(v, _mm_mul_ps(havok_vector_from_one_number(dot * 2.0f), vector_part));
	v = _mm_add_ps(v, _mm_mul_ps(havok_vector_from_one_number(w * 2.0f), cross));
}

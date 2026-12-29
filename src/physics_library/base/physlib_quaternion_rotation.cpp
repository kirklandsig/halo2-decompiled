// @flags /O2 /GL-
// The physics library uses quaternions to find the rotation between two orientations, extract its
// axis and rotate vectors.
#include "physlib_quaternions.h"
#include "physlib_joint_solver.h"
#include "physlib_matrix_compare.h"
#include "float_rounding.h"

#include <xmmintrin.h>

extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_matrix_lane_count];
#define physlib_quaternion_sign_mask g_physlib_vector_sign_mask

enum { k_physlib_quaternion_scalar_lane = 3 };

// Copies the scalar to all four lanes so it scales every component of a vector.
inline __m128 physlib_vector_from_one_number(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Stores the rotation from the current orientation to the target for two unit quaternions.
// It multiplies target by the conjugate of current. The scalar part is the four-component dot product of target and current.
// The destination must be separate from both inputs.
// @retail 0x2db630
void s_physlib_quaternion::physlib_quaternion_get_difference(
	s_physlib_quaternion const &target, s_physlib_quaternion const &current)
{
	v = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(current.v, current.v, k_joint_shuffle_yzx), _mm_shuffle_ps(target.v, target.v, k_joint_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(current.v, current.v, k_joint_shuffle_zxy), _mm_shuffle_ps(target.v, target.v, k_joint_shuffle_yzx)));
	v = _mm_add_ps(v, _mm_mul_ps(physlib_vector_from_one_number(-target.v.m128_f32[k_physlib_quaternion_scalar_lane]), current.v));
	v = _mm_add_ps(v, _mm_mul_ps(physlib_vector_from_one_number(current.v.m128_f32[k_physlib_quaternion_scalar_lane]), target.v));
	__m128 const product = _mm_mul_ps(target.v, current.v);
	// Swapping halves adds the x and z products and the y and w products. Swapping neighbors combines the sums.
	__m128 sum = _mm_add_ps(_mm_shuffle_ps(product, product, _MM_SHUFFLE(1, 0, 3, 2)), product);
	sum = _mm_add_ps(sum, _mm_shuffle_ps(sum, sum, _MM_SHUFFLE(2, 3, 0, 1)));
	float scalar;
	_mm_store_ss(&scalar, sum);
	v.m128_f32[k_physlib_quaternion_scalar_lane] = scalar;
}

// Extracts the unit axis of the shorter rotation. The vector part must have nonzero length.
// Its inverse length scales all four components, and a negative scalar reverses all four signs.
// physlib_body_set_velocities_to_reach skips this call for turns below 0.001 radians.
// @retail 0x2db6f0
void s_physlib_quaternion::physlib_quaternion_get_axis(s_physlib_quaternion &out) const
{
	out.v = v;
	__m128 const value = out.v;
	__m128 const squares = _mm_mul_ps(value, value);
	__m128 const sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	out.v = _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_physlib_splat_x), out.v);
	if (v.m128_f32[k_physlib_quaternion_scalar_lane] < 0.0f)
	{
		out.v = _mm_xor_ps(out.v, *(__m128 const *)physlib_quaternion_sign_mask);
	}
}

// Rotates the input vector v by a unit quaternion and stores the result here.
// With vector part q and scalar part w, the result is
// (2w^2 - 1) v + 2 (q . v) q + 2 w (q x v).
// @retail 0x2db7a0
void s_physlib_quaternion_rotated_vector::physlib_quaternion_rotate_vector(s_physlib_quaternion const &rotation, s_physlib_quaternion_rotated_vector const &vector)
{
	__m128 const input_vector = vector.v;
	float const w = rotation.v.m128_f32[k_physlib_quaternion_scalar_lane];
	v = _mm_mul_ps(physlib_vector_from_one_number(PORT_UNROUNDED(w) * w * 2.0f - 1.0f), input_vector);

	// The vector part retains the sine of the half angle as its length.
	__m128 vector_part = rotation.v;
	vector_part.m128_f32[k_physlib_quaternion_scalar_lane] = 0.0f;
	__m128 const product = _mm_mul_ps(vector_part, input_vector);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
	__m128 const cross = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(vector_part, vector_part, k_joint_shuffle_yzx),
			_mm_shuffle_ps(input_vector, input_vector, k_joint_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(vector_part, vector_part, k_joint_shuffle_zxy),
			_mm_shuffle_ps(input_vector, input_vector, k_joint_shuffle_yzx)));
	v = _mm_add_ps(v, _mm_mul_ps(physlib_vector_from_one_number(dot * 2.0f), vector_part));
	v = _mm_add_ps(v, _mm_mul_ps(physlib_vector_from_one_number(w * 2.0f), cross));
}

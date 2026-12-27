// @flags /O2 /GL-
// Quaternion multiplication combines two rotations into one. To find the rate of change of a
// body's orientation, the motion integrator multiplies half the angular velocity (with a zero
// scalar part) by the current orientation.

#include "havok_motion_integration.h"
#include "havok_joint_solver.h"

// Returns the cross product of the two vector parts. The scalar part occupies the last lane.
inline __m128 havok_quaternion_vector_cross(__m128 const &a, __m128 const &b)
{
	__m128 b_yzx = _mm_shuffle_ps(b, b, k_joint_shuffle_yzx);
	__m128 b_zxy = _mm_shuffle_ps(b, b, k_joint_shuffle_zxy);
	__m128 a_zxy = _mm_shuffle_ps(a, a, k_joint_shuffle_zxy);
	__m128 a_yzx = _mm_shuffle_ps(a, a, k_joint_shuffle_yzx);
	__m128 second = _mm_mul_ps(a_zxy, b_yzx);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

// Copies the scalar into all four lanes for multiplication.
inline __m128 havok_quaternion_broadcast_scalar(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_havok_splat_x);
}

// Stores the quaternion product left * right in this quaternion. The product applies right first.
// The destination must be separate from both inputs because the vector part is written before
// the scalar part is calculated.
// @retail 0x319300
void c_havok_rotation_quaternion::havok_quaternion_multiply(c_havok_rotation_quaternion const &left, c_havok_rotation_quaternion const &right)
{
	int const scalar_lane = k_havok_matrix_lane_count - 1;
	vector = havok_quaternion_vector_cross(left.vector, right.vector);
	vector = _mm_add_ps(vector, _mm_mul_ps(havok_quaternion_broadcast_scalar(left.vector.m128_f32[scalar_lane]), right.vector));
	vector = _mm_add_ps(vector, _mm_mul_ps(havok_quaternion_broadcast_scalar(right.vector.m128_f32[scalar_lane]), left.vector));
	__m128 products = _mm_mul_ps(left.vector, right.vector);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(products, products, k_havok_splat_z),
		_mm_add_ss(_mm_shuffle_ps(products, products, k_havok_splat_y), products)));
#if GAME_BUILD
	/* The PC version keeps the scalar product in double precision until it subtracts the
	   vector dot product. This matches the original single rounding at the store. */
	vector.m128_f32[scalar_lane] = (float)((double)left.vector.m128_f32[scalar_lane] * right.vector.m128_f32[scalar_lane] - dot);
#else
	vector.m128_f32[scalar_lane] = left.vector.m128_f32[scalar_lane] * right.vector.m128_f32[scalar_lane] - dot;
#endif
}

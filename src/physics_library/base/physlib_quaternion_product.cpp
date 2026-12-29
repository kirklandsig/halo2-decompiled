// @flags /O2 /GL-
// Quaternion multiplication combines two rotations into one. To find the rate of change of a
// body's orientation, the motion integrator multiplies half the angular velocity (with a zero
// scalar part) by the current orientation.

#include "physlib_motion_integration.h"
#include "physlib_joint_solver.h"
#include "float_rounding.h"

// Returns the cross product of the two vector parts. The scalar part occupies the last lane.
inline __m128 physlib_quaternion_vector_cross(__m128 const &a, __m128 const &b)
{
	__m128 b_yzx = _mm_shuffle_ps(b, b, k_joint_shuffle_yzx);
	__m128 b_zxy = _mm_shuffle_ps(b, b, k_joint_shuffle_zxy);
	__m128 a_zxy = _mm_shuffle_ps(a, a, k_joint_shuffle_zxy);
	__m128 a_yzx = _mm_shuffle_ps(a, a, k_joint_shuffle_yzx);
	__m128 second = _mm_mul_ps(a_zxy, b_yzx);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

// Copies the scalar into all four lanes for multiplication.
inline __m128 physlib_quaternion_broadcast_scalar(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Stores the quaternion product left * right in this quaternion. The product applies right first.
// The destination must be separate from both inputs because the vector part is written before
// the scalar part is calculated.
// @retail 0x319300
void c_physlib_rotation_quaternion::physlib_quaternion_multiply(c_physlib_rotation_quaternion const &left, c_physlib_rotation_quaternion const &right)
{
	int const scalar_lane = k_physlib_matrix_lane_count - 1;
	components = physlib_quaternion_vector_cross(left.components, right.components);
	components = _mm_add_ps(components, _mm_mul_ps(physlib_quaternion_broadcast_scalar(left.components.m128_f32[scalar_lane]), right.components));
	components = _mm_add_ps(components, _mm_mul_ps(physlib_quaternion_broadcast_scalar(right.components.m128_f32[scalar_lane]), left.components));
	__m128 products = _mm_mul_ps(left.components, right.components);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(products, products, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(products, products, k_physlib_splat_y), products)));
	// One rounding, as in the original, where the difference is stored.
	components.m128_f32[scalar_lane] =
		PORT_UNROUNDED(left.components.m128_f32[scalar_lane]) * right.components.m128_f32[scalar_lane] - dot;
}

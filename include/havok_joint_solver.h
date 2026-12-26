/* Hinge and ragdoll solvers turn the local joint frames into world axes, measure their angles and write
   the operations that keep the two bodies together. */

#ifndef HAVOK_JOINT_SOLVER_H
#define HAVOK_JOINT_SOLVER_H
#include "havok_constraint_types.h"
#include "havok_solver_rows.h"

#define k_joint_motion_transform_offset 0x80
#define k_joint_sign_bit 0x80000000
#define k_joint_shuffle_yzx 0xc9
#define k_joint_shuffle_zxy 0xd2

/* The solver advances these two output pointers independently as it writes rows and operations. */
struct s_havok_joint_operation_cursors
{
	__m128 *term;
	unsigned char *ops;
};

/* The first two words of the solver input point to the bodies' solver data. */
struct s_havok_joint_solver_pair
{
	long body_a;
	long body_b;
};

/* A joint reads each body's world transform from its motion. */
struct s_havok_joint_body_view
{
	unsigned char unknown00[0x3c];
	unsigned char *motion;
	__forceinline s_havok_joint_body_transform const *transform() const
	{
		return (s_havok_joint_body_transform const *)(motion + k_joint_motion_transform_offset);
	}
};

/* Hinge solvers use these sign bits to reverse an axle. */
__declspec(align(16)) static unsigned long const joint_sign_bits[k_havok_matrix_lane_count] =
	{k_joint_sign_bit, k_joint_sign_bit, k_joint_sign_bit, k_joint_sign_bit};

/* Write a joint header at ops and advance past it. Results is the address of the first result.
   The stride between results is in bytes. The term cursor stays in place. */
void __cdecl havok_solver_begin_joint(s_havok_joint_solver_pair const *input,
	s_havok_joint_operation_cursors *output, long results, long result_stride);

/* Return an angle from minus pi to pi radians. Two zero arguments give zero. */
float __cdecl havok_approximate_atan2(float sine, float cosine);

/* Rotate count local vectors without translation. The caller translates the pivot separately. */
static __forceinline void rotate_joint_vectors(__m128 *out, __m128 const *in,
	s_havok_joint_body_transform const *transform, long count)
{
	for (; count > 0; --count, ++in, ++out)
	{
		__m128 v = *in;
		__m128 z = _mm_mul_ps(transform->rotation[2], _mm_shuffle_ps(v, v, k_havok_splat_z));
		__m128 y = _mm_mul_ps(transform->rotation[1], _mm_shuffle_ps(v, v, k_havok_splat_y));
		__m128 x = _mm_mul_ps(transform->rotation[0], _mm_shuffle_ps(v, v, k_havok_splat_x));
		*out = _mm_add_ps(_mm_add_ps(x, y), z);
	}
}

static __forceinline __m128 joint_cross(__m128 const &left, __m128 const &right)
{
	__m128 reverse = _mm_mul_ps(_mm_shuffle_ps(left, left, k_joint_shuffle_zxy),
		_mm_shuffle_ps(right, right, k_joint_shuffle_yzx));
	__m128 forward = _mm_mul_ps(_mm_shuffle_ps(left, left, k_joint_shuffle_yzx),
		_mm_shuffle_ps(right, right, k_joint_shuffle_zxy));
	return _mm_sub_ps(forward, reverse);
}

/* Return the sum of x, y and z in the first lane. */
static __forceinline __m128 joint_sum_three(__m128 const &vector)
{
	__m128 xy = _mm_add_ss(_mm_shuffle_ps(vector, vector, k_havok_splat_y), vector);
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, k_havok_splat_z), xy);
}

/* Use only x, y and z in the dot product. */
static __forceinline float joint_dot(__m128 const &left, __m128 const &right)
{
	float result;
	_mm_store_ss(&result, joint_sum_three(_mm_mul_ps(left, right)));
	return result;
}

/* Scale all lanes by the reciprocal length of the first three. The direction must be nonzero. */
static __forceinline __m128 joint_normalize(__m128 const &vector)
{
	__m128 norm = joint_sum_three(_mm_mul_ps(vector, vector));
	__m128 inverse = _mm_rsqrt_ss(norm);
	__m128 error = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(norm, inverse), inverse));
	__m128 corrected = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), error);
	return _mm_mul_ps(_mm_shuffle_ps(corrected, corrected, k_havok_splat_x), vector);
}

#endif

// A rigid body step advances the centre of mass and orientation from the current velocities.
// The fourth component of the previous centre stores the distance swept at the motion's radius.

#ifndef HAVOK_MOTION_INTEGRATION_H
#define HAVOK_MOTION_INTEGRATION_H
#include "havok_motion_base.h"

// The PC build widens the first factor so the sweep distance rounds only when stored,
// as it does in the original floating-point calculation.
#if GAME_BUILD
#define MOTION_UNROUNDED (double)
#else
#define MOTION_UNROUNDED
#endif

struct s_havok_rotation_quaternion
{
	__m128 field_0;
	void havok_quaternion_normalize();
};

class c_havok_rotation_quaternion
{
public:
	__m128 vector;

	// The result is the quaternion product a * b, in that order.
	void havok_quaternion_multiply(c_havok_rotation_quaternion const &a, c_havok_rotation_quaternion const &b);
};

struct s_havok_quaternion
{
	__m128 v;
};

struct s_havok_quaternion_rotated_vector
{
	__m128 v;

	void havok_quaternion_rotate_vector(s_havok_quaternion const &rotation, s_havok_quaternion_rotated_vector const &vector);
};

// The mask clears the scalar component when angular velocity becomes a quaternion.
#ifdef MOTION_STEP_LOCAL_MASK
static __declspec(align(16)) const unsigned long g_havok_motion_xyz_mask[4] = {0xffffffff, 0xffffffff, 0xffffffff, 0};
#else
extern __declspec(align(16)) const unsigned long g_havok_motion_xyz_mask[4];
#endif

inline __m128 havok_motion_broadcast_scalar(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

inline __m128 havok_motion_rotate_vector(s_havok_motion_rotation_matrix const &rotation, __m128 const &vector)
{
	__m128 z = _mm_mul_ps(rotation.column[2], _mm_shuffle_ps(vector, vector, 0xaa));
	__m128 y = _mm_mul_ps(rotation.column[1], _mm_shuffle_ps(vector, vector, 0x55));
	__m128 x = _mm_mul_ps(rotation.column[0], _mm_shuffle_ps(vector, vector, 0));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

struct s_havok_motion_vector
{
	__m128 v;

	void set_mul(__m128 const &a, __m128 const &b) { v = _mm_mul_ps(a, b); }
	void add_mul(__m128 const &a, __m128 const &b) { v = _mm_add_ps(v, _mm_mul_ps(a, b)); }
	void set_and(__m128 const &mask) { v = _mm_and_ps(v, mask); }
	float &operator()(int i) { return v.m128_f32[i]; }
	float xyz_length() const
	{
		__m128 squares = _mm_mul_ps(v, v);
		__m128 sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
		float length;
		_mm_store_ss(&length, _mm_sqrt_ss(sum));
		return length;
	}
};

inline s_havok_motion_vector &havok_motion_as_vector(__m128 &v)
{
	return *(s_havok_motion_vector *)&v;
}

// Sphere and diagonal motions save both velocities for interpolation and normalize the new rotation.
// Both steps recover the body origin by subtracting the rotated local centre from the world centre.
// One rotates the offset with the matrix and the other uses the quaternion directly.
#define HAVOK_MOTION_STEP \
	__forceinline void havok_motion_integrate_pose(float const *step) \
	{ \
		saved_linear = world_linear_velocity; \
		saved_angular = world_angular_velocity; \
		previous_centre_and_sweep = world_centre_and_fraction; \
		havok_motion_as_vector(world_centre_and_fraction).add_mul(havok_motion_broadcast_scalar(*step), world_linear_velocity); \
		havok_motion_as_vector(previous_centre_and_sweep)(3) = MOTION_UNROUNDED sweep_radius * *step * havok_motion_as_vector(world_angular_velocity).xyz_length(); \
		c_havok_rotation_quaternion spin; \
		havok_motion_as_vector(spin.vector).set_mul(havok_motion_broadcast_scalar(0.5f), world_angular_velocity); \
		spin.vector = _mm_and_ps(spin.vector, *(__m128 const *)g_havok_motion_xyz_mask); \
		c_havok_rotation_quaternion change; \
		change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation); \
		rotation = _mm_add_ps(rotation, _mm_mul_ps(havok_motion_broadcast_scalar(*step), change.vector)); \
		((s_havok_rotation_quaternion *)&rotation)->havok_quaternion_normalize(); \
		transform_rotation.havok_rotation_from_quaternion(&rotation); \
	} \
	__forceinline void havok_motion_step_with_matrix(float const *step) \
	{ \
		havok_motion_integrate_pose(step); \
		transform_translation = _mm_sub_ps(world_centre_and_fraction, havok_motion_rotate_vector(transform_rotation, local_centre_inverse_mass)); \
		havok_motion_as_vector(world_centre_and_fraction)(3) = 1.0f; \
	} \
	__forceinline void havok_motion_step_with_quaternion(float const *step) \
	{ \
		havok_motion_integrate_pose(step); \
		{ \
			s_havok_quaternion_rotated_vector centre; \
			centre.havok_quaternion_rotate_vector(*(s_havok_quaternion const *)&rotation, *(s_havok_quaternion_rotated_vector const *)&local_centre_inverse_mass); \
			transform_translation = _mm_sub_ps(world_centre_and_fraction, centre.v); \
		} \
		havok_motion_as_vector(world_centre_and_fraction)(3) = 1.0f; \
	}

#endif

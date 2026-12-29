/* A rigid body step advances the center of mass and orientation from the current velocities.
   The fourth component of the previous center stores the distance swept by rotation at sweep_radius.
   The fourth component of the current center stores the fraction of the step completed.
   Both are written through the vector class, not as angular_sweep_distance and sweep_fraction,
   to match the original's code. */

#ifndef HAVOK_MOTION_INTEGRATION_H
#define HAVOK_MOTION_INTEGRATION_H
#include "havok_motion_base.h"
#include "havok_quaternions.h"
#include "float_rounding.h"

#define k_havok_angular_sweep_lane 3
#define k_havok_sweep_fraction_lane 3
#define k_havok_motion_keep_lane 0xffffffff
#define k_havok_half_angular_velocity_factor 0.5f

/* The integrator uses the same four lanes for arithmetic on velocities, centers and rotations. */
struct s_havok_motion_vector
{
	__m128 v;

	void set_mul(__m128 const &factor, __m128 const &vector)
	{
		v = _mm_mul_ps(factor, vector);
	}
	void add_mul(__m128 const &factor, __m128 const &vector)
	{
		v = _mm_add_ps(v, _mm_mul_ps(factor, vector));
	}
	void set_and(__m128 const &mask) { v = _mm_and_ps(v, mask); }
	float &operator()(int lane) { return v.m128_f32[lane]; }
	float xyz_length() const
	{
		__m128 squares = _mm_mul_ps(v, v);
		__m128 sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_havok_splat_z),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, k_havok_splat_y), squares));
		float length;
		_mm_store_ss(&length, _mm_sqrt_ss(sum));
		return length;
	}
};

/* The mask clears the scalar component when angular velocity becomes a quaternion.
   havok_diagonal_motion.cpp defines MOTION_STEP_LOCAL_MASK before it includes this header and gets
   its own copy. The other files share the copy in havok_sphere_motion_integration.cpp. */
#ifdef MOTION_STEP_LOCAL_MASK
static __declspec(align(16)) const unsigned long g_havok_motion_xyz_mask[k_havok_matrix_lane_count] =
	{k_havok_motion_keep_lane, k_havok_motion_keep_lane, k_havok_motion_keep_lane, 0};
#else
extern __declspec(align(16)) const unsigned long g_havok_motion_xyz_mask[k_havok_matrix_lane_count];
#endif

inline __m128 havok_motion_broadcast_scalar(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_havok_splat_x);
}

/* Rotate a body offset into world axes without translating it. */
inline __m128 havok_motion_rotate_vector(s_havok_motion_rotation_matrix const &rotation, __m128 const &vector)
{
	__m128 z = _mm_mul_ps(rotation.column[2], _mm_shuffle_ps(vector, vector, k_havok_splat_z));
	__m128 y = _mm_mul_ps(rotation.column[1], _mm_shuffle_ps(vector, vector, k_havok_splat_y));
	__m128 x = _mm_mul_ps(rotation.column[0], _mm_shuffle_ps(vector, vector, k_havok_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

/* Return a reference to the same four lanes as a motion vector. Writes change the original vector. */
inline s_havok_motion_vector &havok_motion_as_vector(__m128 &vector)
{
	return *(s_havok_motion_vector *)&vector;
}

/* HAVOK_MOTION_STEP adds three member functions to a motion class. The class must have the fields
   saved_linear and saved_angular.
   havok_motion_integrate_pose advances the center and orientation of a sphere or diagonal
   motion by *step seconds. It saves the velocities for interpolation and normalizes the new rotation.
   spin is half the angular velocity as a quaternion with a zero scalar. Its product with the rotation
   is the change of the rotation per second.
   Both step functions call it, recover the body origin and set the sweep fraction to 1.
   They subtract the rotated local center from the world center to get the origin.
   havok_motion_step_with_matrix rotates the offset with the rotation matrix.
   havok_motion_step_with_quaternion uses the quaternion directly.
   The quaternion routines share one four-lane rotation, with the scalar in the last lane. */
#define HAVOK_MOTION_STEP \
	__forceinline void havok_motion_integrate_pose(float const *step) \
	{ \
		saved_linear = world_linear_velocity; \
		saved_angular = world_angular_velocity; \
		previous_centre_and_sweep = world_centre_and_fraction; \
		havok_motion_as_vector(world_centre_and_fraction).add_mul( \
			havok_motion_broadcast_scalar(*step), world_linear_velocity); \
		havok_motion_as_vector(previous_centre_and_sweep)(k_havok_angular_sweep_lane) = PORT_UNROUNDED(sweep_radius) * \
			*step * havok_motion_as_vector(world_angular_velocity).xyz_length(); \
		c_havok_rotation_quaternion spin; \
		havok_motion_as_vector(spin.components).set_mul( \
			havok_motion_broadcast_scalar(k_havok_half_angular_velocity_factor), world_angular_velocity); \
		spin.components = _mm_and_ps(spin.components, *(__m128 const *)g_havok_motion_xyz_mask); \
		c_havok_rotation_quaternion change; \
		change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation); \
		rotation = _mm_add_ps(rotation, _mm_mul_ps(havok_motion_broadcast_scalar(*step), change.components)); \
		((s_havok_rotation_quaternion *)&rotation)->havok_quaternion_normalize(); \
		transform_rotation.havok_rotation_from_quaternion(&rotation); \
	} \
	__forceinline void havok_motion_step_with_matrix(float const *step) \
	{ \
		havok_motion_integrate_pose(step); \
		transform_translation = _mm_sub_ps(world_centre_and_fraction, \
			havok_motion_rotate_vector(transform_rotation, local_centre_inverse_mass)); \
		havok_motion_as_vector(world_centre_and_fraction)(k_havok_sweep_fraction_lane) = 1.0f; \
	} \
	__forceinline void havok_motion_step_with_quaternion(float const *step) \
	{ \
		havok_motion_integrate_pose(step); \
		{ \
			s_havok_quaternion_rotated_vector centre; \
			centre.havok_quaternion_rotate_vector(*(s_havok_quaternion const *)&rotation, \
				*(s_havok_quaternion_rotated_vector const *)&local_centre_inverse_mass); \
			transform_translation = _mm_sub_ps(world_centre_and_fraction, centre.v); \
		} \
		havok_motion_as_vector(world_centre_and_fraction)(k_havok_sweep_fraction_lane) = 1.0f; \
	}

#endif

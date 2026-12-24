// @flags /O2 /GL-
// Havok (third-party physics library): rigid motions' methods built on the
// motion step (include/havok_motion_integration.h): a step from velocities the
// solver hands back, scaled, and a step back to a moment within the last
// step from the velocities kept.
#include "sphere_motion.h"

// one body's velocities as the solver hands them back, 0x80 bytes each
struct s_havok_sphere_solver_result
{
	char unknown0[0x10];
	__m128 next_linear_velocity;
	__m128 next_angular_velocity;
	char unknown30[0x10];
	__m128 linear_velocity;
	__m128 angular_velocity;
	char unknown60[0x20];
};

// a move by a length of time from the velocities kept, with the
// transform's position from the quaternion
__forceinline void c_havok_sphere_motion::havok_sphere_motion_replay_velocities(float duration, float fraction)
{
	float length = duration * fraction;
	previous_centre_and_sweep = world_centre_and_fraction;
	havok_motion_as_vector(world_centre_and_fraction).add_mul(havok_motion_broadcast_scalar(length), saved_40);
	previous_centre_and_sweep.m128_f32[3] = MOTION_UNROUNDED havok_motion_as_vector(saved_50).xyz_length() * sweep_radius * length;
	c_havok_rotation_quaternion change;
	{
		c_havok_rotation_quaternion spin;
		havok_motion_as_vector(spin.vector).set_mul(havok_motion_broadcast_scalar(0.5f), saved_50);
		spin.vector = _mm_and_ps(spin.vector, *(__m128 const *)g_havok_motion_xyz_mask);
		change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation);
	}
	rotation = _mm_add_ps(rotation, _mm_mul_ps(havok_motion_broadcast_scalar(length), change.vector));
	((s_havok_rotation_quaternion *)&rotation)->havok_quaternion_normalize();
	transform_rotation.havok_rotation_from_quaternion(&rotation);
	{
		s_havok_quaternion_rotated_vector centre;
		centre.havok_quaternion_rotate_vector(*(s_havok_quaternion const *)&rotation, *(s_havok_quaternion_rotated_vector const *)&local_centre_inverse_mass);
		transform_translation = _mm_sub_ps(world_centre_and_fraction, centre.v);
	}
	havok_motion_as_vector(world_centre_and_fraction)(3) = 1.0f;
}

// the velocities taken from the solver's result, scaled, then a step, and
// the velocities set to the result's next two vectors, their last lanes
// cleared; the next result is returned
// @retail 0x31a0d0
void const *c_havok_sphere_motion::read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result)
{
	havok_motion_as_vector(world_linear_velocity).set_mul(havok_motion_broadcast_scalar(scale), result->linear_velocity);
	havok_motion_as_vector(world_angular_velocity).set_mul(havok_motion_broadcast_scalar(scale), result->angular_velocity);
	havok_motion_step_with_matrix(step);
	world_linear_velocity = result->next_linear_velocity;
	world_angular_velocity = result->next_angular_velocity;
	havok_motion_as_vector(world_linear_velocity).set_and(*(__m128 const *)g_havok_motion_xyz_mask);
	havok_motion_as_vector(world_angular_velocity).set_and(*(__m128 const *)g_havok_motion_xyz_mask);
	return result + 1;
}

// the motion moved to a moment within the last step: back by the part of the
// step its position's last lane records, then on by the part given, which
// is recorded in its place
// @retail 0x31a2b0
void c_havok_sphere_motion::interpolate(float time, float step_length)
{
	havok_sphere_motion_replay_velocities(-step_length, havok_motion_as_vector(world_centre_and_fraction)(3));
	havok_sphere_motion_replay_velocities(time, step_length);
	havok_motion_as_vector(world_centre_and_fraction)(3) = time;
}

// the velocities taken from the solver's result, scaled, their last lanes
// cleared, then a step with the transform's position from the quaternion;
// the next result is returned
// @retail 0x31a500
void const *c_havok_scaled_sphere_motion::read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result)
{
	havok_motion_as_vector(world_linear_velocity).set_mul(havok_motion_broadcast_scalar(scale), result->linear_velocity);
	havok_motion_as_vector(world_angular_velocity).set_mul(havok_motion_broadcast_scalar(scale), result->angular_velocity);
	havok_motion_as_vector(world_linear_velocity).set_and(*(__m128 const *)g_havok_motion_xyz_mask);
	havok_motion_as_vector(world_angular_velocity).set_and(*(__m128 const *)g_havok_motion_xyz_mask);
	havok_motion_step_with_quaternion(step);
	return result + 1;
}

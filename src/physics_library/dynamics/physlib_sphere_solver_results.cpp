// @flags /O2 /GL-
// Both sphere motions advance the body with the solver's mean velocities and save them
// so they can return to an intermediate point in the step. Ordinary sphere motion then
// adopts the solver's final velocities. Scaled sphere motion keeps the means.
#include "sphere_motion.h"
#include "float_rounding.h"

// Moves and turns the body by its saved velocities, forward or backward in time.
// The product of the two arguments is the signed time to replay. The rewind passes
// the negated step duration first and the forward pass gives the fraction first.
// The quaternion rotates the local center of mass to recover the body's origin from its world center.
// In c_motion_fields the fourth components of the previous and current centers hold
// angular_sweep_distance and sweep_fraction. The vector accesses match the original's code.
// Each replay sets sweep_fraction to one. The caller then records the requested fraction.
__forceinline void c_physlib_sphere_motion::physlib_sphere_motion_replay_velocities(float first_time_factor, float second_time_factor)
{
	unrounded_real signed_time = PORT_UNROUNDED(first_time_factor) * second_time_factor;
	previous_centre_and_sweep = world_centre_and_fraction;
	physlib_motion_as_vector(world_centre_and_fraction).add_mul(physlib_motion_broadcast_scalar(signed_time),
		saved_linear);
	previous_centre_and_sweep.m128_f32[3] =
		PORT_UNROUNDED(physlib_motion_as_vector(saved_angular).xyz_length()) * sweep_radius * signed_time;

	// The quaternion views use the same four floats as the stored rotation.
	// Masking off the fourth lane makes the spin a quaternion with zero scalar part.
	c_physlib_rotation_quaternion change;
	{
		c_physlib_rotation_quaternion spin;
		physlib_motion_as_vector(spin.components).set_mul(physlib_motion_broadcast_scalar(0.5f), saved_angular);
		spin.components = _mm_and_ps(spin.components, *(__m128 const *)g_physlib_motion_xyz_mask);
		change.physlib_quaternion_multiply(spin, *(c_physlib_rotation_quaternion const *)&rotation);
	}
	rotation = _mm_add_ps(rotation, _mm_mul_ps(physlib_motion_broadcast_scalar(signed_time), change.components));
	((s_physlib_rotation_quaternion *)&rotation)->physlib_quaternion_normalize();
	transform_rotation.physlib_rotation_from_quaternion(&rotation);
	{
		s_physlib_quaternion_rotated_vector centre;
		centre.physlib_quaternion_rotate_vector(*(s_physlib_quaternion const *)&rotation,
			*(s_physlib_quaternion_rotated_vector const *)&local_centre_inverse_mass);
		transform_translation = _mm_sub_ps(world_centre_and_fraction, centre.v);
	}
	physlib_motion_as_vector(world_centre_and_fraction)(3) = 1.0f;
}

// Advances the body with the solver's mean velocities and then adopts its final velocities.
// The scale converts the accumulated velocities into means for this step.
// The final velocities have their fourth components cleared.
// The return value points to the next body's result.
// @retail 0x31a0d0
void const *c_physlib_sphere_motion::read_state(s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result)
{
	physlib_motion_as_vector(world_linear_velocity).set_mul(physlib_motion_broadcast_scalar(scale), result->accumulated_linear);
	physlib_motion_as_vector(world_angular_velocity).set_mul(physlib_motion_broadcast_scalar(scale), result->accumulated_angular);
	physlib_motion_step_with_matrix(step);
	world_linear_velocity = result->next_linear_velocity;
	world_angular_velocity = result->next_angular_velocity;
	physlib_motion_as_vector(world_linear_velocity).set_and(*(__m128 const *)g_physlib_motion_xyz_mask);
	physlib_motion_as_vector(world_angular_velocity).set_and(*(__m128 const *)g_physlib_motion_xyz_mask);
	return result + 1;
}

// Moves the body to the requested fraction of the step by rewinding and replaying its saved velocities.
// The fourth component of the world center records the fraction already taken.
// @retail 0x31a2b0
void c_physlib_sphere_motion::interpolate(float fraction, float step_length)
{
	// Reading sweep_fraction through the vector here keeps the port compiler from moving an address calculation.
	physlib_sphere_motion_replay_velocities(-step_length, physlib_motion_as_vector(world_centre_and_fraction)(3));
	physlib_sphere_motion_replay_velocities(fraction, step_length);
	physlib_motion_as_vector(world_centre_and_fraction)(3) = fraction;
}

// Advances the body with the solver's mean velocities and keeps them for the next step.
// The scale converts the accumulated velocities into means. This motion clears their
// fourth components before moving. It uses the quaternion to place the body and returns
// the next body's result.
// @retail 0x31a500
void const *c_physlib_scaled_sphere_motion::read_state(s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result)
{
	physlib_motion_as_vector(world_linear_velocity).set_mul(physlib_motion_broadcast_scalar(scale), result->accumulated_linear);
	physlib_motion_as_vector(world_angular_velocity).set_mul(physlib_motion_broadcast_scalar(scale), result->accumulated_angular);
	physlib_motion_as_vector(world_linear_velocity).set_and(*(__m128 const *)g_physlib_motion_xyz_mask);
	physlib_motion_as_vector(world_angular_velocity).set_and(*(__m128 const *)g_physlib_motion_xyz_mask);
	physlib_motion_step_with_quaternion(step);
	return result + 1;
}

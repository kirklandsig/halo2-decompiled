// @flags /O2 /GL-
// A body with diagonal inertia moves at the mean solver velocities for one step, then takes the final
// solver velocities for the next step. The sweep is the path between the two poses.
// Each body axis has its own moment of inertia, the resistance to turning about that axis.
// MOTION_STEP_LOCAL_MASK makes physlib_motion_integration.h define the mask of the three spatial lanes in this file.
// Without it, the header declares the mask that the other files share.
#define MOTION_STEP_LOCAL_MASK
#include "physlib_diagonal_motion.h"
#include "float_rounding.h"
#include <string.h>

// Clears the fourth component while preserving the three spatial ones.
inline void physlib_clear_w(__m128 &vector)
{
	__m128 mask;
	memcpy(&mask, g_physlib_motion_xyz_mask, sizeof(mask));
	vector = _mm_and_ps(vector, mask);
}

// Advances the body's pose by one step and returns a pointer to the next solver record.
// Multiplying the accumulated velocities by scale gives the means saved for the sweep.
// The starting orientation converts the mean angular velocity to world coordinates.
// The final orientation converts the next angular velocity.
// @retail 0x31b4c0
s_physlib_solver_motion_result const *c_physlib_diagonal_inertia_motion::physlib_diagonal_motion_apply_solution(float const *step, float scale, s_physlib_solver_motion_result const *result)
{
	physlib_motion_as_vector(world_linear_velocity).set_mul(physlib_motion_broadcast_scalar(scale), result->accumulated_linear);
	physlib_motion_as_vector(world_angular_velocity).set_mul(physlib_motion_broadcast_scalar(scale),
		physlib_motion_rotate_vector(transform_rotation, result->accumulated_angular));
	saved_linear = world_linear_velocity;
	saved_angular = world_angular_velocity;

	// Save the old center and the distance swept by rotation at the body's sweep radius.
	previous_centre_and_sweep = world_centre_and_fraction;
	physlib_motion_as_vector(world_centre_and_fraction).add_mul(physlib_motion_broadcast_scalar(*step), world_linear_velocity);
	// The fourth lane is angular_sweep_distance.
	// This form stands to match the original's code.
	physlib_motion_as_vector(previous_centre_and_sweep)(k_physlib_angular_sweep_lane) =
		PORT_UNROUNDED(sweep_radius) * *step * physlib_motion_as_vector(world_angular_velocity).xyz_length();

	// Integrate the rotation with angular velocity as a quaternion whose scalar part is zero.
	c_physlib_rotation_quaternion spin;
	physlib_motion_as_vector(spin.components).set_mul(physlib_motion_broadcast_scalar(k_physlib_half_angular_velocity_factor), world_angular_velocity);
	physlib_clear_w(spin.components);
	c_physlib_rotation_quaternion change;
	// Multiplication and normalization use two views of the same four rotation components.
	change.physlib_quaternion_multiply(spin, *(c_physlib_rotation_quaternion const *)&rotation);
	rotation = _mm_add_ps(rotation, _mm_mul_ps(physlib_motion_broadcast_scalar(*step), change.components));
	((s_physlib_rotation_quaternion *)&rotation)->physlib_quaternion_normalize();
	transform_rotation.physlib_rotation_from_quaternion(&rotation);
	transform_translation = _mm_sub_ps(world_centre_and_fraction,
		physlib_motion_rotate_vector(transform_rotation, local_centre_inverse_mass));
	sweep_fraction = 1.0f;

	// The solver's final velocities already have their end-of-step values.
	world_linear_velocity = result->next_linear_velocity;
	world_angular_velocity = physlib_motion_rotate_vector(transform_rotation, result->next_angular_velocity);
	physlib_clear_w(world_linear_velocity);
	physlib_clear_w(world_angular_velocity);
	return result + 1;
}

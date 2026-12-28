// @flags /O2 /GL-
// During a sweep, the body uses its saved velocities to reconstruct the pose at a requested fraction of the step.
// The quaternion operations read the same four rotation components through different types.
// The local centre shares a vector with inverse mass. Only its first three lanes give the position.
#include "havok_diagonal_motion.h"
#include "havok_motion_force_view.h"
#include "havok_motion_integration.h"
#include "float_rounding.h"

// Reconstructs the body's pose at the requested fraction of the step using its saved velocities.
// It first rewinds the stored fraction, then advances from the start of the sweep.
// To turn the body, each pass multiplies half the angular velocity, as a quaternion with a zero scalar, by the
// rotation. It adds that product times the step to the rotation and normalizes the sum.
// The rotated local center then gives the body's origin.
// The two passes use double precision for the time step and single precision for vector updates to match the
// original's code. The vector updates take a float, while the sweep distance uses the double step directly.
// @retail 0x31b700
void c_havok_motion_force_view::interpolate_sweep(float fraction, float delta_time)
{
	{
		double step = PORT_UNROUNDED(-delta_time) * sweep_fraction;
		previous_centre_and_sweep = world_centre_and_fraction;
		havok_motion_as_vector(world_centre_and_fraction).add_mul(havok_motion_broadcast_scalar(step), saved_linear);
		angular_sweep_distance = havok_motion_as_vector(saved_angular).xyz_length() * sweep_radius * step;
		{
			c_havok_rotation_quaternion spin;
			havok_motion_as_vector(spin.components).set_mul(havok_motion_broadcast_scalar(k_havok_half_angular_velocity_factor), saved_angular);
			spin.components = _mm_and_ps(spin.components, *(__m128 const *)g_havok_motion_xyz_mask);
			c_havok_rotation_quaternion change;
			change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation);
			rotation = _mm_add_ps(rotation, _mm_mul_ps(havok_motion_broadcast_scalar(step), change.components));
			((s_havok_rotation_quaternion *)&rotation)->havok_quaternion_normalize();
		}
		transform_rotation.havok_rotation_from_quaternion(&rotation);
		{
			s_havok_quaternion_rotated_vector centre;
			centre.havok_quaternion_rotate_vector(*(s_havok_quaternion const *)&rotation,
				*(s_havok_quaternion_rotated_vector const *)&local_centre_inverse_mass);
			transform_translation = _mm_sub_ps(world_centre_and_fraction, centre.v);
		}
	}
	sweep_fraction = 1.0f;

	// Advance from the rewound pose using the same saved velocities.
	// The 1.0 just stored in sweep_fraction is temporary. The requested fraction replaces it at the end.
	{
		double step = PORT_UNROUNDED(fraction) * delta_time;
		previous_centre_and_sweep = world_centre_and_fraction;
		havok_motion_as_vector(world_centre_and_fraction).add_mul(havok_motion_broadcast_scalar(step), saved_linear);
		angular_sweep_distance = havok_motion_as_vector(saved_angular).xyz_length() * sweep_radius * step;
		{
			c_havok_rotation_quaternion spin;
			havok_motion_as_vector(spin.components).set_mul(havok_motion_broadcast_scalar(k_havok_half_angular_velocity_factor), saved_angular);
			spin.components = _mm_and_ps(spin.components, *(__m128 const *)g_havok_motion_xyz_mask);
			c_havok_rotation_quaternion change;
			change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation);
			rotation = _mm_add_ps(rotation, _mm_mul_ps(havok_motion_broadcast_scalar(step), change.components));
			((s_havok_rotation_quaternion *)&rotation)->havok_quaternion_normalize();
		}
		transform_rotation.havok_rotation_from_quaternion(&rotation);
		{
			s_havok_quaternion_rotated_vector centre;
			centre.havok_quaternion_rotate_vector(*(s_havok_quaternion const *)&rotation,
				*(s_havok_quaternion_rotated_vector const *)&local_centre_inverse_mass);
			transform_translation = _mm_sub_ps(world_centre_and_fraction, centre.v);
		}
	}
	sweep_fraction = fraction;
}

// Places the body along its sweep. The force view shares the pose and both saved velocities.
void c_havok_diagonal_inertia_motion::interpolate(float fraction, float step_length)
{
	((c_havok_motion_force_view *)this)->interpolate_sweep(fraction, step_length);
}

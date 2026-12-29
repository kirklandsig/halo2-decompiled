// @flags /O2 /GL-
// Moves a body with diagonal inertia to any fraction of its last step. The body keeps the two velocities of the step
// for this. The path through the step is called the sweep.
// The quaternion operations read the same four rotation components through different types.
// The local center shares a vector with inverse mass. Only its first three lanes give the position.
#include "havok_diagonal_motion.h"
#include "havok_motion_force_view.h"
#include "havok_motion_integration.h"
#include "float_rounding.h"

// Reconstructs the body's pose at the requested fraction of the step using its saved velocities.
// It first rewinds the stored fraction, then advances from the start of the sweep.
// To turn the body, each pass multiplies half the angular velocity, as a quaternion with a zero scalar, by the
// rotation. It adds that product times the step to the rotation and normalizes the sum.
// Subtracting the rotated local center from the world center gives the body's origin.
// The two passes use double precision for the time step and single precision for vector updates to match the
// original's code. The vector updates take a float, while the sweep distance uses the double step directly.
// @retail 0x31b700
void c_havok_motion_force_view::interpolate_sweep(float fraction, float delta_time)
{
	// Rewind from the stored fraction to the start of the step.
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
	// The body stands at the start of the step now, at fraction 0. The 1 is temporary: the last line replaces it.
	sweep_fraction = 1.0f;

	// Advance from the rewound pose using the same saved velocities.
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

// Places the body at a fraction of its last step, which took step_length seconds.
// interpolate_sweep does this on a view of the motion that names the fields it needs.
void c_havok_diagonal_inertia_motion::interpolate(float fraction, float step_length)
{
	((c_havok_motion_force_view *)this)->interpolate_sweep(fraction, step_length);
}

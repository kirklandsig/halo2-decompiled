// @flags /O2 /GL-
// A force produces torque when its line of action misses the centre of mass. During a sweep, the body uses
// its saved velocities to reconstruct the pose at a requested fraction of the step.
#include "havok_diagonal_motion.h"
#include "layout_checks.h"
#include "havok_motion_integration.h"

// This view of c_havok_diagonal_inertia_motion has the force and the torque that wait for the next update. Its
// diagonal is one vector here.
class c_havok_motion_force_view : public c_motion_fields
{
public:
	__m128 saved_linear;
	__m128 saved_angular;
	__m128 diagonal; /* Three inverse moments in body axes and the inverse mass. */
	__m128 force;
	__m128 torque; /* The fourth lane flags pending torque. */

	/* Accumulates the force and the torque from its world point of application about the center of mass. */
	void add_force_at(__m128 const &added_force, __m128 const &point);

	/* Rewinds the stored fraction and advances by fraction times delta_time in seconds, without clamping. */
	void interpolate_sweep(float fraction, float delta_time);
};
CHECK_SIZE(c_havok_motion_force_view, 0x110);
CHECK_OFFSET(c_havok_motion_force_view, force, 0xf0);
CHECK_OFFSET(c_havok_motion_force_view, torque, 0x100);

// The fourth component tells the next velocity update to apply the accumulated torque.
// @retail 0x31acd0
void c_havok_motion_force_view::add_force_at(__m128 const &added_force, __m128 const &point)
{
	force = _mm_add_ps(force, added_force);
	__m128 const arm = _mm_sub_ps(point, world_centre_and_fraction);
	__m128 const applied = added_force;
	__m128 const moment = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, 0xc9), _mm_shuffle_ps(applied, applied, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, 0xd2), _mm_shuffle_ps(applied, applied, 0xc9)));
	torque = _mm_add_ps(torque, moment);
	havok_motion_as_vector(torque)(3) = 1.0f;
}

// The body first rewinds the stored fraction, then advances from the start of the sweep.
// The two passes use double precision for the time step and single precision for vector updates to match the
// original's code. The vector updates take a float, while the sweep distance uses the double step directly.
// @retail 0x31b700
void c_havok_motion_force_view::interpolate_sweep(float fraction, float delta_time)
{
	{
		double step = MOTION_UNROUNDED -delta_time * havok_motion_as_vector(world_centre_and_fraction)(3);
		previous_centre_and_sweep = world_centre_and_fraction;
		havok_motion_as_vector(world_centre_and_fraction).add_mul(havok_motion_broadcast_scalar(step), saved_linear);
		havok_motion_as_vector(previous_centre_and_sweep)(3) = havok_motion_as_vector(saved_angular).xyz_length() * sweep_radius * step;
		{
			c_havok_rotation_quaternion spin;
			havok_motion_as_vector(spin.vector).set_mul(havok_motion_broadcast_scalar(0.5f), saved_angular);
			spin.vector = _mm_and_ps(spin.vector, *(__m128 const *)g_havok_motion_xyz_mask);
			c_havok_rotation_quaternion change;
			change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation);
			rotation = _mm_add_ps(rotation, _mm_mul_ps(havok_motion_broadcast_scalar(step), change.vector));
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
	havok_motion_as_vector(world_centre_and_fraction)(3) = 1.0f;

	// Advance from the rewound pose using the same saved velocities.
	{
		double step = MOTION_UNROUNDED fraction * delta_time;
		previous_centre_and_sweep = world_centre_and_fraction;
		havok_motion_as_vector(world_centre_and_fraction).add_mul(havok_motion_broadcast_scalar(step), saved_linear);
		havok_motion_as_vector(previous_centre_and_sweep)(3) = havok_motion_as_vector(saved_angular).xyz_length() * sweep_radius * step;
		{
			c_havok_rotation_quaternion spin;
			havok_motion_as_vector(spin.vector).set_mul(havok_motion_broadcast_scalar(0.5f), saved_angular);
			spin.vector = _mm_and_ps(spin.vector, *(__m128 const *)g_havok_motion_xyz_mask);
			c_havok_rotation_quaternion change;
			change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation);
			rotation = _mm_add_ps(rotation, _mm_mul_ps(havok_motion_broadcast_scalar(step), change.vector));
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
	havok_motion_as_vector(world_centre_and_fraction)(3) = fraction;
}

void c_havok_diagonal_inertia_motion::push_at(__m128 const &added_force, __m128 const &point)
{
	((c_havok_motion_force_view *)this)->add_force_at(added_force, point);
}

void c_havok_diagonal_inertia_motion::interpolate(float fraction, float step_length)
{
	((c_havok_motion_force_view *)this)->interpolate_sweep(fraction, step_length);
}

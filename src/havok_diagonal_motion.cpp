// @flags /O2 /GL-
#define MOTION_STEP_LOCAL_MASK
#include "motion_31ad80.h"
#include <string.h>
inline void havok_clear_w(__m128 &value)
{
	__m128 mask;
	memcpy(&mask, g_havok_motion_xyz_mask, sizeof(mask));
	value = _mm_and_ps(value, mask);
}
// Advances a body with diagonal inertia using the solver velocities and saves the final velocities.
// @retail 0x31b4c0
s_havok_solver_motion_result const *c_havok_diagonal_inertia_motion::havok_diagonal_motion_apply_solution(float const *step, float scale, s_havok_solver_motion_result const *result)
{
	as_vector_319f70(world_linear_velocity).set_mul(broadcast_319f70(scale), result->linear);
	as_vector_319f70(world_angular_velocity).set_mul(broadcast_319f70(scale), rotate_319f70(transform_rotation, result->angular));
	saved_40 = world_linear_velocity;
	saved_50 = world_angular_velocity;
	previous_centre_and_sweep = world_centre_and_fraction;
	as_vector_319f70(world_centre_and_fraction).add_mul(broadcast_319f70(*step), world_linear_velocity);
	as_vector_319f70(previous_centre_and_sweep)(3) = field_c * *step * as_vector_319f70(world_angular_velocity).xyz_length();
	c_havok_rotation_quaternion spin;
	as_vector_319f70(spin.vector).set_mul(broadcast_319f70(0.5f), world_angular_velocity);
	havok_clear_w(spin.vector);
	c_havok_rotation_quaternion change;
	change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation);
	rotation = _mm_add_ps(rotation, _mm_mul_ps(broadcast_319f70(*step), change.vector));
	((s_havok_rotation_quaternion *)&rotation)->havok_quaternion_normalize();
	transform_rotation.havok_rotation_from_quaternion(&rotation);
	transform_translation = _mm_sub_ps(world_centre_and_fraction, rotate_319f70(transform_rotation, local_centre_inverse_mass));
	as_vector_319f70(world_centre_and_fraction)(3) = 1.0f;
	world_linear_velocity = result->next_linear;
	world_angular_velocity = rotate_319f70(transform_rotation, result->next_angular);
	havok_clear_w(world_linear_velocity);
	havok_clear_w(world_angular_velocity);
	return result + 1;
}

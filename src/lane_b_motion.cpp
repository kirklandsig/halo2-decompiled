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
	as_vector_319f70(field_40).set_mul(broadcast_319f70(scale), result->linear);
	as_vector_319f70(field_50).set_mul(broadcast_319f70(scale), rotate_319f70(transform_rotation, result->angular));
	saved_40 = field_40;
	saved_50 = field_50;
	field_60 = field_70;
	as_vector_319f70(field_70).add_mul(broadcast_319f70(*step), field_40);
	as_vector_319f70(field_60)(3) = field_c * *step * as_vector_319f70(field_50).xyz_length();
	c_havok_rotation_quaternion spin;
	as_vector_319f70(spin.vector).set_mul(broadcast_319f70(0.5f), field_50);
	havok_clear_w(spin.vector);
	c_havok_rotation_quaternion change;
	change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation);
	rotation = _mm_add_ps(rotation, _mm_mul_ps(broadcast_319f70(*step), change.vector));
	((s_havok_rotation_quaternion *)&rotation)->havok_quaternion_normalize();
	transform_rotation.havok_rotation_from_quaternion(&rotation);
	transform_translation = _mm_sub_ps(field_70, rotate_319f70(transform_rotation, field_20));
	as_vector_319f70(field_70)(3) = 1.0f;
	field_40 = result->next_linear;
	field_50 = rotate_319f70(transform_rotation, result->next_angular);
	havok_clear_w(field_40);
	havok_clear_w(field_50);
	return result + 1;
}

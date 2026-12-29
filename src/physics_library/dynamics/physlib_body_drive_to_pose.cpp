// @flags /O2 /GL-
// The physics library moves a rigid body towards a target pose by setting its velocities for one step.
// The caller supplies the game tick rate in ticks per second. The rotation helpers stay in
// physlib_quaternion_rotation.cpp to match the original's code.
#include <xmmintrin.h>
#include <math.h>
#include "physlib_components.h"
#include "physlib_matrix_compare.h"
#include "physlib_body_drive_to_pose.h"
#include "physlib_quaternions.h"

#define k_pi 3.1415927f
#define k_minimum_turn_angle_radians 0.001f

// Copies the same number into all four components.
inline __m128 physlib_vector_from_one_number(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Returns the angle in radians, clamping the result to 0 or pi for cosines outside [-1, 1].
static inline float physlib_angle_from_cosine(float cosine)
{
	if (fabs(cosine) >= 1.0f)
	{
		if (cosine > 0.0f)
		{
			return 0.0f;
		}
		return k_pi;
	}
	return (float)acos(cosine);
}

// Sets the velocities for a step of 1 / frequency seconds toward the target pose.
// Turns below 0.001 radians give zero angular velocity. Before setting each velocity, the body
// requests activation if its island (the group of bodies that sleep together) is asleep.
// @retail 0x2db880
void __cdecl physlib_body_set_velocities_to_reach(s_physlib_vector4 const *position, c_component_rotation const *rotation, real frequency, c_physlib_rigid_body_view *body)
{
	__m128 linear_velocity;
	c_physlib_body_motion_state *motion = body->m_motion;
	{
		s_physlib_quaternion_rotated_vector target_center_of_mass;
		// The quaternion helpers and velocity setters use different views of the same four floats.
		target_center_of_mass.physlib_quaternion_rotate_vector((s_physlib_quaternion const &)rotation->value,
			(s_physlib_quaternion_rotated_vector const &)motion->m_local_centre_inverse_mass);
		// Rotation can move the center of mass even when the body's origin stays put.
		target_center_of_mass.v = _mm_add_ps(target_center_of_mass.v, position->m_quad);
		// The four-lane subtraction includes the sweep fraction immediately after the three coordinates.
		linear_velocity = _mm_sub_ps(target_center_of_mass.v, *(__m128 const *)&motion->m_center_of_mass);
		linear_velocity = _mm_mul_ps(physlib_vector_from_one_number(frequency), linear_velocity);
	}
	if (!body->body_is_simulating().m_bool && body->m_simulation_island)
	{
		body->activate();
	}
	s_physlib_quaternion angular_velocity;
	body->m_motion->setLinearVelocity((s_physlib_vector4 const &)linear_velocity);
	{
		s_physlib_quaternion rotation_change;
		// Target times the conjugate of the current rotation gives the turn in world coordinates.
		rotation_change.physlib_quaternion_get_difference((s_physlib_quaternion const &)rotation->value,
			(s_physlib_quaternion const &)body->m_motion->m_rotation);
		((s_physlib_rotation_quaternion *)&rotation_change)->physlib_quaternion_normalize();
		// The scalar part is the cosine of half the angle. Its magnitude gives the shorter way round.
		float const angle = physlib_angle_from_cosine((float)fabs(rotation_change.v.m128_f32[3])) * 2.0f;
		if (angle < k_minimum_turn_angle_radians)
		{
			angular_velocity.v = _mm_setzero_ps();
		}
		else
		{
			rotation_change.physlib_quaternion_get_axis(angular_velocity);
			angular_velocity.v = _mm_mul_ps(physlib_vector_from_one_number(frequency * angle), angular_velocity.v);
		}
	}
	if (!body->body_is_simulating().m_bool && body->m_simulation_island)
	{
		body->activate();
	}
	body->m_motion->setAngularVelocity((s_physlib_vector4 const &)angular_velocity.v);
}

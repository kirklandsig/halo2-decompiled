// @flags /O2 /GL-
// Havok moves a rigid body towards a target pose by setting its velocities for one step.
// The caller supplies the game tick rate in ticks per second. The rotation helpers stay in
// havok_quaternion_rotation.cpp to match the original's code.
#include <xmmintrin.h>
#include <math.h>
#include "havok_components.h"
#include "havok_body_drive_to_pose.h"
#include "havok_quaternions.h"

#define k_pi 3.1415927f
#define k_minimum_turn_angle_radians 0.001f

// Copies the same number into all four components.
inline __m128 havok_vector_from_one_number(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// This view reads the motion's centers and rotation and calls its two velocity setters.
// The numbered methods hold the places of operations declared in c_motion_dispatch in havok_motion_base.h.
// The world center here includes the fourth component that follows m_center_of_mass in havok_components.h.
class c_havok_motion_velocity_control
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}
	virtual void slot_13() {}
	virtual void slot_14() {}
	virtual void slot_15() {}
	virtual void slot_16() {}
	virtual void slot_17() {}
	virtual void slot_18() {}
	virtual void slot_19() {}
	// These slots set linear and angular velocity, respectively.
	virtual void store_linear_velocity(__m128 const *velocity) {}
	virtual void store_angular_velocity(__m128 const *velocity) {}

	// The vectors below need 16-byte alignment, which puts the first field of the class at offset 0x10 and
	// not directly behind the virtual table pointer.
	char unknown10[0x20 - 0x10];
	// The local centre of mass is relative to the body's origin.
	s_havok_quaternion_rotated_vector local_center_of_mass;
	s_havok_quaternion rotation;
	char unknown40[0x70 - 0x40];
	// This is the current centre of mass in world coordinates.
	__m128 world_center_of_mass;
};
CHECK_OFFSET(c_havok_motion_velocity_control, local_center_of_mass, 0x20);
CHECK_OFFSET(c_havok_motion_velocity_control, world_center_of_mass, 0x70);

// Returns the angle in radians, clamping the result to 0 or pi for cosines outside [-1, 1].
static inline float havok_angle_from_cosine(float cosine)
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
// requests activation if its island is asleep.
// @retail 0x2db880
void __cdecl havok_body_set_velocities_to_reach(hkVector4 const *position, c_component_rotation const *rotation, real frequency, hkRigidBody *body)
{
	__m128 linear_velocity;
	c_havok_motion_velocity_control *motion = (c_havok_motion_velocity_control *)body->m_motion;
	{
		s_havok_quaternion_rotated_vector target_center_of_mass;
		target_center_of_mass.havok_quaternion_rotate_vector((s_havok_quaternion const &)rotation->value, motion->local_center_of_mass);
		// Rotation can move the centre of mass even when the body's origin stays put.
		target_center_of_mass.v = _mm_add_ps(target_center_of_mass.v, position->m_quad);
		linear_velocity = _mm_sub_ps(target_center_of_mass.v, motion->world_center_of_mass);
		linear_velocity = _mm_mul_ps(havok_vector_from_one_number(frequency), linear_velocity);
	}
	if (!body->body_is_simulating().m_bool && body->m_simulation_island)
	{
		body->activate();
	}
	s_havok_quaternion angular_velocity;
	((c_havok_motion_velocity_control *)body->m_motion)->store_linear_velocity(&linear_velocity);
	{
		s_havok_quaternion rotation_change;
		// Target times the conjugate of the current rotation gives the turn in world coordinates.
		rotation_change.havok_quaternion_get_difference((s_havok_quaternion const &)rotation->value,
			((c_havok_motion_velocity_control *)body->m_motion)->rotation);
		((s_havok_rotation_quaternion *)&rotation_change)->havok_quaternion_normalize();
		// The scalar part is the cosine of half the angle. Its magnitude gives the shorter way round.
		float const angle = havok_angle_from_cosine((float)fabs(rotation_change.v.m128_f32[3])) * 2.0f;
		if (angle < k_minimum_turn_angle_radians)
		{
			angular_velocity.v = _mm_setzero_ps();
		}
		else
		{
			rotation_change.havok_quaternion_get_axis(angular_velocity);
			angular_velocity.v = _mm_mul_ps(havok_vector_from_one_number(frequency * angle), angular_velocity.v);
		}
	}
	if (!body->body_is_simulating().m_bool && body->m_simulation_island)
	{
		body->activate();
	}
	((c_havok_motion_velocity_control *)body->m_motion)->store_angular_velocity(&angular_velocity.v);
}

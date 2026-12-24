// @flags /O2 /GL-
// Moving a rigid body to a pose by setting the velocities that bring it there in one step. The rotation
// helpers stay in havok_quaternion_rotation.cpp to match the original's code. Havok is a third-party physics
// library.
#include <xmmintrin.h>
#include <math.h>
#include "havok_components.h"

// a vector of four copies of a float
inline __m128 havok_vector_from_one_number(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

struct s_havok_quaternion
{
	__m128 v;

	void havok_quaternion_get_difference(s_havok_quaternion const &a, s_havok_quaternion const &b);
	void havok_quaternion_get_axis(s_havok_quaternion &out) const;
};

struct s_havok_quaternion_rotated_vector
{
	__m128 v;

	void havok_quaternion_rotate_vector(s_havok_quaternion const &rotation, s_havok_quaternion_rotated_vector const &vector);
};

// a rotation as a quaternion with the scalar part last; set makes it from a rotation matrix
class c_component_rotation
{
public:
	hkVector4 value;
	void set(hkRotation const &rotation);
};

// a quaternion as havok_quaternion_normalize sees it, which normalizes it in place
struct s_havok_rotation_quaternion
{
	__m128 field_0;
	void havok_quaternion_normalize();
};

// a body's motion as havok_body_set_velocities_to_reach sees it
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
	// set the linear and the angular velocity
	virtual void slot_20(__m128 const *velocity) {}
	virtual void slot_21(__m128 const *velocity) {}

	// The virtual table pointer takes 16 bytes, because the class holds vectors.
	char unknown10[0x20 - 0x10];
	// the centre of mass, in the body's own space
	s_havok_quaternion_rotated_vector local_center_of_mass;
	s_havok_quaternion rotation;
	char unknown40[0x70 - 0x40];
	// the centre of mass, in the world
	__m128 world_center_of_mass;
};

// the angle whose cosine is given, clamped to 0 or pi outside -1 to 1
static inline float havok_angle_from_cosine(float cosine)
{
	if (fabs(cosine) >= 1.0f)
	{
		if (cosine > 0.0f)
		{
			return 0.0f;
		}
		return 3.14159274f;
	}
	return (float)acos(cosine);
}

// Sets the velocities that bring the body to the position and the rotation in one step of 1 / frequency
// seconds. A turn of less than 0.001 radians is left out: the angular velocity is then zero. A body asleep
// in an island is woken before each velocity is set.
// @retail 0x2db880
void __cdecl havok_body_set_velocities_to_reach(hkVector4 const *position, c_component_rotation const *rotation, real frequency, hkRigidBody *body)
{
	__m128 linear;
	c_havok_motion_velocity_control *motion = (c_havok_motion_velocity_control *)body->m_motion;
	{
		s_havok_quaternion_rotated_vector center;
		center.havok_quaternion_rotate_vector(*(s_havok_quaternion const *)rotation, motion->local_center_of_mass);
		// the target centre of mass in the world, then its offset from the present one times the frequency
		center.v = _mm_add_ps(center.v, position->m_quad);
		linear = _mm_sub_ps(center.v, motion->world_center_of_mass);
		linear = _mm_mul_ps(havok_vector_from_one_number(frequency), linear);
	}
	if (!body->body_is_simulating().m_bool && body->m_simulation_island)
	{
		body->activate();
	}
	s_havok_quaternion angular;
	((c_havok_motion_velocity_control *)body->m_motion)->slot_20(&linear);
	{
		s_havok_quaternion change;
		change.havok_quaternion_get_difference(*(s_havok_quaternion const *)rotation, ((c_havok_motion_velocity_control *)body->m_motion)->rotation);
		((s_havok_rotation_quaternion *)&change)->havok_quaternion_normalize();
		// The scalar part is the cosine of half the angle. Its magnitude gives the shorter way round.
		float const angle = havok_angle_from_cosine((float)fabs(change.v.m128_f32[3])) * 2.0f;
		if (angle < 0.001f)
		{
			angular.v = _mm_setzero_ps();
		}
		else
		{
			change.havok_quaternion_get_axis(angular);
			angular.v = _mm_mul_ps(havok_vector_from_one_number(frequency * angle), angular.v);
		}
	}
	if (!body->body_is_simulating().m_bool && body->m_simulation_island)
	{
		body->activate();
	}
	((c_havok_motion_velocity_control *)body->m_motion)->slot_21(&angular.v);
}

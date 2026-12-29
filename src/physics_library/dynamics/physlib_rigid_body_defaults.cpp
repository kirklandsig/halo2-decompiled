// @flags /O2 /GL-
// The default description of a rigid body puts the body at rest at the origin with unit mass,
// identity rotation and inertia, and its center of mass at the local origin.
#include "physlib_motion_description.h"
#include "physlib_motion_kinds.h"
#include "physlib_motion_deactivator.h"

#define k_physlib_default_angular_damping 0.05f
#define k_physlib_default_restitution 0.4f

// Sets the body's rotation to the identity quaternion.
// Its vector part is zero and its scalar part is one.
inline void physlib_body_set_identity_rotation(__m128 &rotation)
{
	rotation = _mm_setzero_ps();
	rotation.m128_f32[3] = 1.0f;
}

inline void physlib_body_set_identity_inertia(__m128 *columns)
{
	columns[0] = _mm_setzero_ps();
	columns[1] = _mm_setzero_ps();
	columns[2] = _mm_setzero_ps();
	columns[0].m128_f32[0] = 1.0f;
	columns[1].m128_f32[1] = 1.0f;
	columns[2].m128_f32[2] = 1.0f;
}

// Set the default pose, velocities, mass properties, damping and material coefficients of a rigid body.
// _physlib_motion_kind_any_dynamic selects sphere motion if the three diagonal entries of the inertia matrix
// are close enough, and diagonal inertia motion otherwise.
// k_physlib_motion_deactivator_kind gives the body its own sleep tests. Each compares the body's position
// and rotation with a saved pose.
// @retail 0x311340
s_physlib_body_description::s_physlib_body_description()
{
	transform_translation = _mm_setzero_ps();
	physlib_body_set_identity_rotation(orientation);
	linear_velocity = _mm_setzero_ps();
	angular_velocity = _mm_setzero_ps();
	physlib_body_set_identity_inertia(local_inertia_matrix);
	inertial_mass = 1.0f;
	local_center_of_mass = _mm_setzero_ps();
	linear_damping_bits = 0;
	angular_damping = k_physlib_default_angular_damping;
	// Both coefficients are stored as the bits of a float.
	*(float *)&friction = 0.5f;
	*(float *)&restitution = k_physlib_default_restitution;
	dynamics_kind = _physlib_motion_kind_any_dynamic;
	deactivator_type = k_physlib_motion_deactivator_kind;
}

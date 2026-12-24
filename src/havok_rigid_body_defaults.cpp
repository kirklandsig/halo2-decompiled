// @flags /O2 /GL-
// Havok (third-party physics library): a body's description as it is built:
// at the origin, not turning or moving, a mass of one with the unit matrix
// and no offset, and its default values.
#include "motion_description_3115a0.h"

// the rotation that turns nothing
inline void havok_body_set_identity_rotation(__m128 &rotation)
{
	rotation = _mm_setzero_ps();
	rotation.m128_f32[3] = 1.0f;
}

// the unit matrix
inline void havok_body_set_identity_inertia(__m128 *rows)
{
	rows[0] = _mm_setzero_ps();
	rows[1] = _mm_setzero_ps();
	rows[2] = _mm_setzero_ps();
	rows[0].m128_f32[0] = 1.0f;
	rows[1].m128_f32[1] = 1.0f;
	rows[2].m128_f32[2] = 1.0f;
}

struct s_havok_body_description : s_havok_body_motion_description
{
	s_havok_body_description();
};

// Specifies a rigid body shape, motion, transform, mass and properties for construction.
// @retail 0x311340
s_havok_body_description::s_havok_body_description()
{
	transform_translation = _mm_setzero_ps();
	havok_body_set_identity_rotation(orientation);
	linear_velocity = _mm_setzero_ps();
	angular_velocity = _mm_setzero_ps();
	havok_body_set_identity_inertia(local_inertia_matrix);
	inertial_mass = 1.0f;
	local_center_of_mass = _mm_setzero_ps();
	linear_damping = 0;
	// floats, though the description copies them as words
	*(float *)&angular_damping = 0.05f;
	*(float *)&field_ac = 0.5f;
	*(float *)&restitution = 0.4f;
	dynamics_kind = 1;
	deactivator_type = 2;
}

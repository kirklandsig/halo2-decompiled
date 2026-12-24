// @flags /O2 /GL-
// A new Havok rigid body starts at rest at the origin with unit mass, identity rotation and inertia,
// and its center of mass at the local origin.
#include "havok_motion_description.h"

inline void havok_body_set_identity_rotation(__m128 &rotation)
{
	rotation = _mm_setzero_ps();
	rotation.m128_f32[3] = 1.0f;
}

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
	// The description copies these floating-point values as whole words.
	*(float *)&angular_damping = 0.05f;
	*(float *)&friction = 0.5f;
	*(float *)&restitution = 0.4f;
	dynamics_kind = 1;
	deactivator_type = 2;
}

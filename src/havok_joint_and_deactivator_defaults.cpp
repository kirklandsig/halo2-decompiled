// @flags /O2 /GL- /GX
#include "havok_joint_types.h"
#include <new>

// Retail inlines these constructors into the nullable placement callbacks.
// Keeping the definitions together allows /O2 to do that; /GX supplies the
// allocation-cleanup exception frames visible in those callbacks.
// @retail 0x3140c0
c_component_joint_snapshot_4::c_component_joint_snapshot_4()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
}
// @retail 0x314860
c_component_joint_snapshot_3::c_component_joint_snapshot_3()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
	length = 0.0f;
}
// Stores the squared shape radius and two pairs of distance and angular limits for a motion deactivator.
// @retail 0x314320
s_havok_deactivation_settings::s_havok_deactivation_settings()
{
	*(float *)&radius_squared = -1.0f;
	strict_distance_limit = 0.01f;
	strict_angle_limit = 0.005f;
	relaxed_distance_limit = 0.1f;
	relaxed_angle_limit = 0.2f;
}

// Constructs a ball and socket description with both pivots at zero in the supplied storage.
// @retail 0x314140
void __cdecl havok_ball_socket_description_initialize(void *storage)
{
	new (storage) c_component_joint_snapshot_4;
}

// Sets default distance and rotation limits and marks the squared radius as unset.
// @retail 0x3143e0
void __cdecl havok_deactivator_settings_initialize(void *storage)
{
	new (storage) s_havok_deactivation_settings;
}

// Constructs a spring description with zero pivots and zero length in the supplied storage.
// @retail 0x3148e0
void __cdecl havok_spring_description_initialize(void *storage)
{
	new (storage) c_component_joint_snapshot_3;
}

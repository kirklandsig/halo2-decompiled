// @flags /O2 /GL- /GX
// These constructors and callbacks initialize joint descriptions and motion limits in caller-supplied
// storage. Ball and socket joints and springs start with both pivots at the origin.
#include "havok_joint_types.h"
#include <new>
#include "havok_joint_and_deactivator_defaults.h"

// The constructors stay with their placement callbacks to match the original's code.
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

// A squared radius of -1 means the shape radius is unset.
// @retail 0x314320
s_havok_deactivation_settings::s_havok_deactivation_settings()
{
	*(float *)&radius_squared = -1.0f;
	strict_distance_limit = 0.01f;
	strict_angle_limit = 0.005f;
	relaxed_distance_limit = 0.1f;
	relaxed_angle_limit = 0.2f;
}

// @retail 0x314140
void __cdecl havok_ball_socket_description_initialize(void *storage)
{
	new (storage) c_component_joint_snapshot_4;
}

// @retail 0x3143e0
void __cdecl havok_deactivator_settings_initialize(void *storage)
{
	new (storage) s_havok_deactivation_settings;
}

// The spring starts at zero length. It needs a positive length to pass validation.
// @retail 0x3148e0
void __cdecl havok_spring_description_initialize(void *storage)
{
	new (storage) c_component_joint_snapshot_3;
}

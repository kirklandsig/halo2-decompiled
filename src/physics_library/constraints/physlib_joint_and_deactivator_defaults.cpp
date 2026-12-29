// @flags /O2 /GL- /GX
// Sets saved joint descriptions and sleep settings to their defaults in caller-supplied storage.
// The physics type registry holds the callbacks, and each callback runs a constructor.
// Ball and socket joints and springs start with both pivots, one in each body, at the origin.
// The sleep limits say how far a body may move and turn and still fall asleep.
#include "physlib_joint_types.h"
#include "physlib_motion_deactivator.h"
#include <new>
#include "physlib_joint_and_deactivator_defaults.h"

#define k_deactivator_default_strict_distance_limit 0.01f
#define k_deactivator_default_strict_rotation_distance_limit 0.005f
#define k_deactivator_default_relaxed_distance_limit 0.1f
#define k_deactivator_default_relaxed_rotation_distance_limit 0.2f

// Initializes both pivots of the ball and socket joint at the origin.
// The constructors stay with their placement callbacks to match the original's code.
// @retail 0x3140c0
s_physlib_ball_socket_description::s_physlib_ball_socket_description()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
}

// @retail 0x314860
s_physlib_spring_description::s_physlib_spring_description()
{
	pivot_a = _mm_setzero_ps();
	pivot_b = _mm_setzero_ps();
	rest_length = 0.0f;
}

// Sets the default strict and relaxed sleep limits and leaves the shape radius unset.
// The description stores the bits of the squared radius as a long.
// @retail 0x314320
s_physlib_deactivation_settings::s_physlib_deactivation_settings()
{
	*(float *)&radius_squared = k_deactivator_radius_squared_unset;
	strict_distance_limit = k_deactivator_default_strict_distance_limit;
	strict_rotation_distance_limit = k_deactivator_default_strict_rotation_distance_limit;
	relaxed_distance_limit = k_deactivator_default_relaxed_distance_limit;
	relaxed_rotation_distance_limit = k_deactivator_default_relaxed_rotation_distance_limit;
}

// @retail 0x314140
void __cdecl physlib_ball_socket_description_initialize(void *storage)
{
	new (storage) s_physlib_ball_socket_description;
}

// @retail 0x3143e0
void __cdecl physlib_deactivator_settings_initialize(void *storage)
{
	new (storage) s_physlib_deactivation_settings;
}

// Initializes a spring description in the supplied storage with a rest length of zero.
// The rest length must be positive to pass validation.
// @retail 0x3148e0
void __cdecl physlib_spring_description_initialize(void *storage)
{
	new (storage) s_physlib_spring_description;
}

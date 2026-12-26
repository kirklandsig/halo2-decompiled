// @flags /O2 /GL- /GX
// Keyframed bodies follow supplied velocities and ignore forces and impulses.
// They give the solver zero inverse mass and zero inverse inertia.
#include "havok_motion_accessors.h"

// @retail 0x3193c0
c_havok_keyframed_motion::c_havok_keyframed_motion(void const *position, void const *orientation)
	: c_motion_dispatch(position, orientation), saved_dynamic_motion(0)
{
	scalar_inverse_inertia = 0;
	havok_motion_set_inverse_mass(0.0f);
	world_centre_and_fraction.m128_f32[3] = 1.0f;
}

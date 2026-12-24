// @flags /O2 /GL- /GX
#include "havok_motion_accessors.h"
// Advances a body from its supplied velocities while ignoring forces and impulses.
// @retail 0x3193c0
c_havok_keyframed_motion::c_havok_keyframed_motion(void const *position,void const *orientation)
	: c_motion_dispatch(position,orientation), source(0)
{
	scalar_inverse_inertia=0;
	havok_motion_set_inverse_mass(0.0f);
	world_centre_and_fraction.m128_f32[3]=1.0f;
}

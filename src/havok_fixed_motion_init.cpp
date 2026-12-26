// @flags /O2 /GL- /GX
// Fixed motion keeps a body stationary while reserving a full record in the physics solver.
#include "havok_motion_accessors.h"

// read_state advances to the next 128-byte solver record without changing the body's pose.
// @retail 0x31a6a0
char const *c_havok_fixed_motion::next_result(s_havok_motion_step const *step, float scale, char const *base)
{
	return base + (long)sizeof(s_havok_motion_output);
}

// Zero inverse mass and inverse inertia keep impulses from changing the motion.
// @retail 0x31a6b0
c_havok_fixed_motion::c_havok_fixed_motion(void const *position, void const *orientation)
	: c_havok_keyframed_motion(position, orientation)
{
	scalar_inverse_inertia = 0;
	havok_motion_set_inverse_mass(0);
	world_centre_and_fraction.m128_f32[3] = 1.0f;
}

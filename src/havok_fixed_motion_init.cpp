// @flags /O2 /GL- /GX
// Fixed motion keeps a body stationary while reserving a full record in the physics solver.
#include "havok_motion_accessors.h"

// The virtual table at 0x4151b0 uses read_state to skip the 128-byte result.
// Neither the time step nor the scale affects the next position.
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

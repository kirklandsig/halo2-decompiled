// @flags /O2 /GL- /GX
// Havok (third-party physics library): returns its third argument offset
// by 0x80 bytes; the first two arguments are unused. And the constructor of
// the object whose vtable (0x4151b0) holds it.
#include "havok_motion_accessors.h"

// @retail 0x31a6a0
char const *c_havok_fixed_motion::next_result(s_havok_motion_step const *, float, char const *base)
{
    return base + 0x80;
}

// Keeps a body stationary and supplies zero velocities and inverse inertia to the solver.
// @retail 0x31a6b0
c_havok_fixed_motion::c_havok_fixed_motion(void const *position, void const *orientation)
	: c_havok_keyframed_motion(position, orientation)
{
	scalar_inverse_inertia = 0;
	havok_motion_set_inverse_mass(0);
	world_centre_and_fraction.m128_f32[3] = 1.0f;
}

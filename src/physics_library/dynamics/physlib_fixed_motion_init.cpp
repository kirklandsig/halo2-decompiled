// @flags /O2 /GL- /GX
// Fixed motion keeps a body stationary while reserving a full record in the physics solver.
#include "physlib_motion_accessors.h"

// Returns the address of the 128-byte solver record after base.
// read_state uses it to step over the body's result without changing its pose.
// @retail 0x31a6a0
char const *c_physlib_fixed_motion::next_result(s_physlib_motion_step const *step, float scale, char const *base)
{
	return base + (long)sizeof(s_physlib_motion_output);
}

// Initializes a stationary body at the given position and orientation.
// Zero inverse mass and inverse inertia keep impulses from changing the motion.
// The sweep fraction is the part of the current step that the center has covered. A new motion starts at the end
// of a step, at 1. The keyframed base has already set the same three values.
// @retail 0x31a6b0
c_physlib_fixed_motion::c_physlib_fixed_motion(void const *position, void const *orientation)
	: c_physlib_keyframed_motion(position, orientation)
{
	scalar_inverse_inertia = 0;
	physlib_motion_set_inverse_mass(0);
	sweep_fraction = 1.0f;
}

// @flags /O2 /GL- /GX
// Keyframed bodies follow supplied velocities and ignore forces and impulses.
// They give the solver zero inverse mass and zero inverse inertia.
#include "physlib_motion_accessors.h"

// @retail 0x3193c0
c_physlib_keyframed_motion::c_physlib_keyframed_motion(void const *position, void const *orientation)
	: c_motion_dispatch(position, orientation), saved_dynamic_motion(0)
{
	scalar_inverse_inertia = 0;
	physlib_motion_set_inverse_mass(0.0f);
	// The fraction of the current step that the center has covered.
	// A keyframed motion starts at the end of a step.
	sweep_fraction = 1.0f;
}

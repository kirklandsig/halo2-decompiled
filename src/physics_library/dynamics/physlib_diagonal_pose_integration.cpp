// @flags /O2 /GL-
// Advances the pose of a body with diagonal inertia by one step.
// The macro PHYSLIB_MOTION_STEP in physlib_motion_integration.h holds the calculation. It first saves both velocities
// for sweep interpolation. Then it advances the center of mass and rebuilds the transform from the
// normalized rotation.

#include "physlib_diagonal_motion.h"

// Saves both velocities for sweep interpolation and advances the body's pose by *step seconds.
// The new rotation matrix converts the local center of mass offset to world space.
// Subtracting that offset from the new center gives the body's origin.
// @retail 0x31b060
void c_physlib_diagonal_motion_step::physlib_diagonal_motion_integrate_pose(float const *step)
{
	physlib_motion_step_with_matrix(step);
}

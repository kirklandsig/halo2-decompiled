// @flags /O2 /GL-
// Before advancing the pose, the motion saves both velocities for sweep interpolation.
// Each step advances the centre of mass and rebuilds the transform from the normalized rotation.

#include "havok_diagonal_motion.h"

// Saves both velocities for sweep interpolation and advances the body's pose by *step seconds.
// The new rotation matrix converts the local center of mass offset to world space.
// Subtracting that offset from the new center gives the body's origin.
// @retail 0x31b060
void c_havok_diagonal_motion_step::havok_diagonal_motion_integrate_pose(float const *step)
{
	havok_motion_step_with_matrix(step);
}

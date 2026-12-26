// @flags /O2 /GL-
// Before advancing the pose, the motion saves both velocities for sweep interpolation.
// Each step advances the centre of mass and rebuilds the transform from the normalized rotation.

#include "havok_diagonal_motion.h"

// The new rotation matrix converts the local centre of mass offset to world space.
// Subtracting that offset from the new centre gives the body's origin.
// @retail 0x31b060
void c_havok_diagonal_motion_step::havok_diagonal_motion_integrate_pose(float const *step)
{
	havok_motion_step_with_matrix(step);
}

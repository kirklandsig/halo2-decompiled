// @flags /O2 /GL-
// Each step saves the sphere's velocities for interpolation, advances its centre and normalizes
// its new rotation. The rotation matrix then places the body relative to its centre of mass.
#include "sphere_motion.h"

extern __declspec(align(16)) const unsigned long g_havok_motion_xyz_mask[4] = {0xffffffff, 0xffffffff, 0xffffffff, 0};

// Saves the sphere's velocities and advances its center and rotation by one step.
// The old center's fourth component stores the sweep radius times the estimated angle in radians.
// The estimate is the angular speed times the step duration.
// @retail 0x319f70
void c_havok_sphere_motion::integrate(s_havok_motion_step const *step)
{
	havok_motion_step_with_matrix(step);
}

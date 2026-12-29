// @flags /O2 /GL-
// Each step saves the sphere's velocities for interpolation, advances its center and normalizes
// its new rotation. The rotation matrix then places the body relative to its center of mass.
#include "sphere_motion.h"

// The step functions in havok_motion_integration.h use this mask to clear the scalar part
// of the angular velocity quaternion. Other motion files share this copy.
extern __declspec(align(16)) const unsigned long g_havok_motion_xyz_mask[k_havok_matrix_lane_count] =
	{k_havok_motion_keep_lane, k_havok_motion_keep_lane, k_havok_motion_keep_lane, 0};

// Saves the sphere's velocities and advances its center and rotation by one step.
// The old center's fourth component stores the sweep radius times the estimated angle in radians.
// The estimate is the angular speed times the step duration.
// @retail 0x319f70
void c_havok_sphere_motion::integrate(s_havok_motion_step const *step)
{
	havok_motion_step_with_matrix(step);
}

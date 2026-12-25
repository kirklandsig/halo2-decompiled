// @flags /O2 /GL-
// Before advancing the pose, the motion saves both velocities for sweep interpolation.
// Each step advances the centre of mass and rebuilds the transform from the normalized rotation.

#include "havok_motion_integration.h"
#include "layout_checks.h"

// This view ends after the saved velocities and inherits the base's virtual destructor.
class c_havok_diagonal_motion_step : public c_havok_motion_dispatch_base
{
public:
	__m128 saved_linear;
	__m128 saved_angular;

	void havok_diagonal_motion_integrate_pose(float const *step);

	HAVOK_MOTION_STEP
};

CHECK_SIZE(c_havok_motion_dispatch_base, 0xc0);
CHECK_OFFSET(c_havok_diagonal_motion_step, sweep_radius, 0xc);
CHECK_OFFSET(c_havok_diagonal_motion_step, local_centre_inverse_mass, 0x20);
CHECK_OFFSET(c_havok_diagonal_motion_step, rotation, 0x30);
CHECK_OFFSET(c_havok_diagonal_motion_step, world_linear_velocity, 0x40);
CHECK_OFFSET(c_havok_diagonal_motion_step, world_angular_velocity, 0x50);
CHECK_OFFSET(c_havok_diagonal_motion_step, previous_centre_and_sweep, 0x60);
CHECK_OFFSET(c_havok_diagonal_motion_step, world_centre_and_fraction, 0x70);
CHECK_OFFSET(c_havok_diagonal_motion_step, transform_rotation, 0x80);
CHECK_OFFSET(c_havok_diagonal_motion_step, transform_translation, 0xb0);
CHECK_OFFSET(c_havok_diagonal_motion_step, saved_linear, 0xc0);
CHECK_OFFSET(c_havok_diagonal_motion_step, saved_angular, 0xd0);
CHECK_SIZE(c_havok_diagonal_motion_step, 0xe0);

// The new rotation matrix converts the local centre of mass offset to world space.
// Subtracting that offset from the new centre gives the body's origin.
// @retail 0x31b060
void c_havok_diagonal_motion_step::havok_diagonal_motion_integrate_pose(float const *step)
{
	havok_motion_step_with_matrix(step);
}

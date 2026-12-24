// @flags /O2 /GL-
// The diagonal motion step stores the linear and angular velocities just after the transform.
// Each step advances the centre of mass and rebuilds the transform from the normalized rotation.

#include "havok_motion_integration.h"
#include <stddef.h>

// This view covers only the fields used by the step and inherits the base's virtual destructor.
class c_havok_diagonal_motion_step : public c_havok_motion_dispatch_base
{
public:
	__m128 saved_40;
	__m128 saved_50;

	void havok_diagonal_motion_integrate_pose(float const *step);

	MOTION_STEP_319F70
};

typedef char assert_31b060_base_extent[(sizeof(c_havok_motion_dispatch_base) == 0xc0) ? 1 : -1];
typedef char assert_31b060_scalar[(offsetof(c_havok_diagonal_motion_step, sweep_radius) == 0xc) ? 1 : -1];
typedef char assert_31b060_centre[(offsetof(c_havok_diagonal_motion_step, local_centre_inverse_mass) == 0x20) ? 1 : -1];
typedef char assert_31b060_rotation[(offsetof(c_havok_diagonal_motion_step, rotation) == 0x30) ? 1 : -1];
typedef char assert_31b060_linear[(offsetof(c_havok_diagonal_motion_step, world_linear_velocity) == 0x40) ? 1 : -1];
typedef char assert_31b060_angular[(offsetof(c_havok_diagonal_motion_step, world_angular_velocity) == 0x50) ? 1 : -1];
typedef char assert_31b060_previous[(offsetof(c_havok_diagonal_motion_step, previous_centre_and_sweep) == 0x60) ? 1 : -1];
typedef char assert_31b060_position[(offsetof(c_havok_diagonal_motion_step, world_centre_and_fraction) == 0x70) ? 1 : -1];
typedef char assert_31b060_axes[(offsetof(c_havok_diagonal_motion_step, transform_rotation) == 0x80) ? 1 : -1];
typedef char assert_31b060_translation[(offsetof(c_havok_diagonal_motion_step, transform_translation) == 0xb0) ? 1 : -1];
typedef char assert_31b060_saved_linear[(offsetof(c_havok_diagonal_motion_step, saved_40) == 0xc0) ? 1 : -1];
typedef char assert_31b060_saved_angular[(offsetof(c_havok_diagonal_motion_step, saved_50) == 0xd0) ? 1 : -1];
typedef char assert_31b060_view_extent[(sizeof(c_havok_diagonal_motion_step) == 0xe0) ? 1 : -1];

// The new rotation matrix converts the local centre of mass offset to world space.
// Subtracting that offset from the new centre gives the body's origin.
// @retail 0x31b060
void c_havok_diagonal_motion_step::havok_diagonal_motion_integrate_pose(float const *step)
{
	havok_motion_step_with_matrix(step);
}

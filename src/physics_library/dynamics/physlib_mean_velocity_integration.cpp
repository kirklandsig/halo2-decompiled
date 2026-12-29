// @flags /O2 /GL-
// The mean velocity motion advances a rigid body with the solver's mean velocities and keeps them after the step.
// The ordinary diagonal inertia motion's step at its current velocities stands here too. Its solver step is in
// physlib_diagonal_motion.cpp and takes the solver's next velocities once it has advanced the pose.
#include "physlib_diagonal_motion.h"

// Advances the pose by one step and returns the next solver result. Multiplying the sums over the solver's
// iterations by scale gives the mean velocities. The angular velocity turns from body to world space,
// and the fourth lanes are cleared.
// The step uses the quaternion to place the body origin.
// @retail 0x31a8c0
s_physlib_solver_motion_result const *c_physlib_mean_velocity_motion::physlib_mean_velocity_motion_advance(float const *step, float scale, s_physlib_solver_motion_result const *result)
{
	physlib_motion_as_vector(world_linear_velocity).set_mul(physlib_motion_broadcast_scalar(scale), result->accumulated_linear);
	physlib_motion_as_vector(world_angular_velocity).set_mul(physlib_motion_broadcast_scalar(scale),
		physlib_motion_rotate_vector(transform_rotation, result->accumulated_angular));
	physlib_motion_as_vector(world_linear_velocity).set_and(*(__m128 const *)g_physlib_motion_xyz_mask);
	physlib_motion_as_vector(world_angular_velocity).set_and(*(__m128 const *)g_physlib_motion_xyz_mask);
	physlib_motion_step_with_quaternion(step);
	return result + 1;
}

// Advances the pose at the velocities the body has now, without a solver result.
void c_physlib_diagonal_inertia_motion::integrate(s_physlib_motion_step const *step)
{
	((c_physlib_diagonal_motion_step *)this)->physlib_diagonal_motion_integrate_pose(&step->delta_time);
}

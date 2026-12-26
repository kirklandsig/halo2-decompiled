// @flags /O2 /GL-
// Havok advances a rigid body using the solver's scaled mean velocities and keeps them after the step.
// Ordinary diagonal inertia motion takes the solver's next velocities once it has advanced the pose.
#include "havok_diagonal_motion.h"

// Scale both velocities, rotate angular velocity from body to world space and clear the fourth lanes.
// The step uses the quaternion to place the body origin. Return the next solver result.
// @retail 0x31a8c0
s_havok_solver_motion_result const *c_havok_mean_velocity_motion::havok_mean_velocity_motion_advance(float const *step, float scale, s_havok_solver_motion_result const *result)
{
	havok_motion_as_vector(world_linear_velocity).set_mul(havok_motion_broadcast_scalar(scale), result->accumulated_linear);
	havok_motion_as_vector(world_angular_velocity).set_mul(havok_motion_broadcast_scalar(scale),
		havok_motion_rotate_vector(transform_rotation, result->accumulated_angular));
	havok_motion_as_vector(world_linear_velocity).set_and(*(__m128 const *)g_havok_motion_xyz_mask);
	havok_motion_as_vector(world_angular_velocity).set_and(*(__m128 const *)g_havok_motion_xyz_mask);
	havok_motion_step_with_quaternion(step);
	return result + 1;
}

void c_havok_diagonal_inertia_motion::integrate(s_havok_motion_step const *step)
{
	((c_havok_diagonal_motion_step *)this)->havok_diagonal_motion_integrate_pose(&step->delta_time);
}

// @flags /O2 /GL-
#include "havok_diagonal_motion.h"
// Havok (third-party physics library): a rigid motion's step from the
// velocities the solver hands back, its angular velocity given in the
// body's own frame (include/havok_motion_integration.h has the step).

// the velocities taken from the solver's result, scaled, the angular one
// turned into the world's frame, their last lanes cleared, then a step with
// the transform's position from the quaternion; the next result is returned
// @retail 0x31a8c0
s_havok_solver_motion_result const *c_havok_mean_velocity_motion::havok_mean_velocity_motion_advance(float const *step, float scale, s_havok_solver_motion_result const *result)
{
	havok_motion_as_vector(world_linear_velocity).set_mul(havok_motion_broadcast_scalar(scale), result->linear_velocity);
	havok_motion_as_vector(world_angular_velocity).set_mul(havok_motion_broadcast_scalar(scale), havok_motion_rotate_vector(transform_rotation, result->angular_velocity));
	havok_motion_as_vector(world_linear_velocity).set_and(*(__m128 const *)g_havok_motion_xyz_mask);
	havok_motion_as_vector(world_angular_velocity).set_and(*(__m128 const *)g_havok_motion_xyz_mask);
	havok_motion_step_with_quaternion(step);
	return result + 1;
}

// Both diagonal-motion tables call the same step on this prefix.
class c_havok_diagonal_motion_step : public c_havok_motion_dispatch_base
{
public:
	__m128 saved_40;
	__m128 saved_50;
	void havok_diagonal_motion_integrate_pose(float const *step);

	MOTION_STEP_319F70
};

typedef char assert_diagonal_step_prefix[
	offsetof(c_havok_diagonal_inertia_motion, saved_40) == offsetof(c_havok_diagonal_motion_step, saved_40) &&
	offsetof(c_havok_diagonal_inertia_motion, saved_50) == offsetof(c_havok_diagonal_motion_step, saved_50) &&
	offsetof(c_havok_diagonal_inertia_motion, diagonal) == sizeof(c_havok_diagonal_motion_step) ? 1 : -1];

void c_havok_diagonal_inertia_motion::integrate(s_havok_motion_step const *step)
{
	((c_havok_diagonal_motion_step *)this)->havok_diagonal_motion_integrate_pose(&step->delta_time);
}

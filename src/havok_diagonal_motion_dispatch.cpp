// @flags /O2 /GL-
// Havok (third-party physics library): a motion object built on 0x31ad80's
// from the same two vectors, with its own table.

#include "havok_diagonal_motion.h"

// Advances a body with diagonal inertia and keeps the velocities averaged over solver iterations.
// @retail 0x31a870
c_havok_mean_velocity_motion::c_havok_mean_velocity_motion(void const *position, void const *orientation)
	: c_havok_diagonal_inertia_motion(position, orientation)
{
}

void const *c_havok_diagonal_inertia_motion::read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result)
{
	return havok_diagonal_motion_apply_solution(&step->delta_time, scale, (s_havok_solver_motion_result const *)result);
}

void const *c_havok_mean_velocity_motion::read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result)
{
	return havok_mean_velocity_motion_advance(&step->delta_time, scale, (s_havok_solver_motion_result const *)result);
}

void c_havok_diagonal_inertia_motion::set_inertia(float const *rows)
{
	set_inertia_diagonal(*(hkRotation const *)rows);
}

void c_havok_diagonal_inertia_motion::set_inverse_inertia(s_havok_inverse_inertia_diagonal const *info)
{
	set_inverse_diagonal(*(hkRotation const *)info);
}

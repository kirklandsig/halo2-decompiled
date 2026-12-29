// @flags /O2 /GL-
// The constructor of the mean velocity motion, and four virtual methods that pass solver results and inertia
// matrices on to the functions that do the work. Diagonal inertia motion and mean velocity motion
// read the same solver records and use only the diagonal entries of inertia matrices.
// Both advance the pose at the mean velocities. Diagonal inertia motion then takes the solver's
// final velocities for the next step. Mean velocity motion keeps the means.
#include "physlib_diagonal_motion.h"

// Starts a mean velocity motion at the supplied pose, with no saved motion or accumulated forces.
// @retail 0x31a870
c_physlib_mean_velocity_motion::c_physlib_mean_velocity_motion(void const *position, void const *orientation)
	: c_physlib_diagonal_inertia_motion(position, orientation)
{
}

// Advances the pose, stores the final velocities and returns the next solver result.
void const *c_physlib_diagonal_inertia_motion::read_state(s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result)
{
	return physlib_diagonal_motion_apply_solution(&step->delta_time, scale, result);
}

// Advances the pose and returns the next solver result. This motion multiplies the accumulated
// velocities by scale and keeps the resulting mean velocities after the sweep.
void const *c_physlib_mean_velocity_motion::read_state(s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result)
{
	return physlib_mean_velocity_motion_advance(&step->delta_time, scale, result);
}

// Stores the reciprocals of the three diagonal entries of the inertia matrix.
// s_physlib_rotation names the three padded columns.
void c_physlib_diagonal_inertia_motion::set_inertia(float const *columns)
{
	set_inertia_diagonal(*(s_physlib_rotation const *)columns);
}

// Copies inverse moments from a matrix with the same column layout.
void c_physlib_diagonal_inertia_motion::set_inverse_inertia(s_physlib_inverse_inertia_diagonal const *matrix)
{
	set_inverse_diagonal(*(s_physlib_rotation const *)matrix);
}

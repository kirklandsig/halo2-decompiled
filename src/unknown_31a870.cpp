// @flags /O2 /GL-
// Havok (third-party physics library): a motion object built on 0x31ad80's
// from the same two vectors, with its own table.

#include "motion_31ad80.h"

// @retail 0x31a870
class_31a870::class_31a870(void const *position, void const *orientation)
	: class_31ad80(position, orientation)
{
}

void const *class_31ad80::read_state(lane_a_motion_step const *step, float scale, solver_result_31a0d0 const *result)
{
	return function_31b4c0(&step->delta_time, scale, (solver_result_31a8c0 const *)result);
}

void const *class_31a870::read_state(lane_a_motion_step const *step, float scale, solver_result_31a0d0 const *result)
{
	return function_31a8c0(&step->delta_time, scale, (solver_result_31a8c0 const *)result);
}

void class_31ad80::set_inertia(float const *rows)
{
	set_inertia_diagonal(*(hkRotation const *)rows);
}

void class_31ad80::set_inverse_inertia(info_319ab0 const *info)
{
	set_inverse_diagonal(*(hkRotation const *)info);
}

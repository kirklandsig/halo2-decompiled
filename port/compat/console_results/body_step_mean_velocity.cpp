// Checks a rigid body's sweep distance after one tick at the solver's mean velocity.
// The rotation matrix starts at identity. The orientation quaternion starts at zero.
// The mean velocity is the accumulated one times a scale. The scale is 1.0f here, so the two are equal.

#include "../../../src/physics_library/dynamics/physlib_mean_velocity_integration.cpp"
#include "check.h"
#include "body_step.h"

static void port_turn(c_physlib_mean_velocity_motion *motion, unsigned long const *speed)
{
	s_physlib_solver_motion_result result = {};

	for (int i = 0; i < k_physlib_matrix_columns; i++)
		motion->transform_rotation.column[i].m128_f32[i] = 1.0f;
	memcpy(&result.accumulated_angular, speed, 3 * sizeof(real));
	motion->physlib_mean_velocity_motion_advance(&port_seconds_per_step, 1.0f, &result);
}

static void port_test(void) { port_check_steps(port_steps, port_turn); }

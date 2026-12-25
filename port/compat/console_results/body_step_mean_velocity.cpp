// port/compat/console_results/body_step_mean_velocity.cpp: the angle that a rigid body turned in a physics step, for a
// motion with mean velocities (src/havok_mean_velocity_integration.cpp).

#include "../../../src/havok_mean_velocity_integration.cpp"
#include "check.h"
#include "body_step.h"

static void port_turn(c_havok_mean_velocity_motion *motion, unsigned long const *speed)
{
	real step = 1.0f / 30.0f;
	s_havok_solver_motion_result result;

	memset(&result, 0, sizeof(result));
	for (int i = 0; i < 3; i++)
		((real *)&motion->transform_rotation)[i * 5] = 1.0f;
	memcpy(&result.angular_velocity, speed, 12);
	motion->havok_mean_velocity_motion_advance(&step, 1.0f, &result);
}

static void port_test(void) { port_check_steps(port_steps, port_turn); }

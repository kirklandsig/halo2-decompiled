// port/compat/console_results/body_step_keyframed.cpp: the angle that a rigid body turned in a physics step, for a
// body moved by key frames (src/havok_motion_accessors.cpp).

#include "../../../src/havok_motion_accessors.cpp"
#include "check.h"
#include "body_step.h"

static void port_turn(c_havok_keyframed_motion *motion, unsigned long const *speed)
{
	real step = 1.0f / 30.0f;

	memcpy(&motion->world_angular_velocity, speed, 12);
	motion->c_havok_keyframed_motion::integrate((s_havok_motion_step const *)&step);
}

static void port_test(void) { port_check_steps(port_steps, port_turn); }

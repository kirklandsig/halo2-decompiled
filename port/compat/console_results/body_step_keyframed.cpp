// Check the angle swept by a body driven by key frames. Compare one tick of integration with the console at six
// angular velocities.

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

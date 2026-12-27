// Checks the sweep distance of a keyframed body after one tick at different angular velocities.

#include "../../../src/havok_motion_accessors.cpp"
#include "check.h"
#include "body_step.h"

static void port_turn(c_havok_keyframed_motion *motion, unsigned long const *speed)
{
	s_havok_motion_step const step = { port_seconds_per_step };

	memcpy(&motion->world_angular_velocity, speed, 3 * sizeof(real));
	motion->c_havok_keyframed_motion::integrate(&step);
}

static void port_test(void) { port_check_steps(port_steps, port_turn); }

#ifndef UNIT_MOTION_H
#define UNIT_MOTION_H

/* the three-phase motion record the unit turning code plans (unit_turn_motion_plan), evens
   (unit_turn_motion_synchronize) and steps (unit_turn_motion_step) */
#include "base_definitions.h"

/* a motion in three phases: an acceleration, a coast and a deceleration */
struct s_unit_motion
{
	bool done;
	byte unknown01[3];
	real position;
	real velocity;
	real acceleration;
	real ramp_up_duration;
	real coast_time;
	real deceleration;
	real braking_duration;
};

bool unit_turn_motion_step(s_unit_motion const *motion, real time, real position, real velocity, real *out_velocity,
	real *out_position);

#endif

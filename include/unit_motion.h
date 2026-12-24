#ifndef UNIT_MOTION_H
#define UNIT_MOTION_H

/* The motion by which a unit turns one angle (yaw or pitch) to its target. unit_turn_motion_plan plans it,
   unit_turn_motion_synchronize makes yaw and pitch end together, and unit_turn_motion_step moves along it. */
#include "base_definitions.h"

/* A motion in three phases, timed in seconds: ramp_up_duration at acceleration, coast_time at a steady speed,
   and braking_duration at deceleration. position is the offset from the target at the start, which the motion
   brings to 0, and velocity the speed at the start. done is set if there is nothing left to move. */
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

// Moves a position and velocity along the motion for a time. Returns true if the motion is over before the
// time is.
bool unit_turn_motion_step(s_unit_motion const *motion, real time, real position, real velocity, real *out_velocity,
	real *out_position);

#endif

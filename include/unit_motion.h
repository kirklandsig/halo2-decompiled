/* A unit plans yaw and pitch separately and tries to make both turns finish together.
   It can adjust the quicker turn only if that turn has an acceleration phase. */

#ifndef UNIT_MOTION_H
#define UNIT_MOTION_H

#include "base_definitions.h"

/* unit_turn_motion_plan fills one plan per axis. The turn accelerates, coasts and brakes
   toward zero offset. All three durations are in seconds. */
struct s_unit_motion
{
	bool done;
	byte unknown01[3];
	real position; /* Current angle minus target angle, in radians. */
	real velocity; /* Radians per second. */
	real acceleration; /* Signed radians per second squared. */
	real ramp_up_duration;
	real coast_time;
	real deceleration; /* Signed radians per second squared. */
	real braking_duration;
};

/* Advance the angle from the target and its angular velocity, returning true if the plan is
   already complete or time remains after braking. Time is in seconds. A completed plan or
   nonpositive time copies both inputs unchanged. A step ending exactly at the end of braking
   returns false. */
bool unit_turn_motion_step(s_unit_motion const *motion, real time, real position, real velocity, real *out_velocity,
	real *out_position);

#endif

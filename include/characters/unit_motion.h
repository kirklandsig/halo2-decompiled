/* Defines the plan of a unit's turn about one axis and the step that carries it out.
   A unit plans yaw and pitch separately and tries to make both turns finish together.
   It can adjust the quicker turn only if that turn has an acceleration phase. */

#ifndef UNIT_MOTION_H
#define UNIT_MOTION_H

#include "base_definitions.h"

/* The plan of a unit's turn about one axis. The turn speeds up, coasts and brakes, to stop at the target angle.
   unit_turn_motion_plan fills it in and unit_turn_motion_step carries it out. All three durations are in seconds. */
struct s_unit_turn_motion
{
	bool done; /* The plan counts as complete. unit_turn_motion_step then changes neither the angle nor the speed. */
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
bool unit_turn_motion_step(s_unit_turn_motion const *motion, real time, real position, real velocity, real *out_velocity,
	real *out_position);

#endif

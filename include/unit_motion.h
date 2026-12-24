#ifndef UNIT_MOTION_H
#define UNIT_MOTION_H

/* A unit plans separate yaw and pitch turns with unit_turn_motion_plan.
   unit_turn_motion_synchronize adjusts the shorter turn to help both finish together.
   unit_turn_motion_step advances each angle. */
#include "base_definitions.h"

/* The turn starts at a signed offset from the target with the given angular velocity. It accelerates,
   coasts at constant speed and brakes toward zero offset. Durations are in seconds. A turn marked
   done needs no further steps. */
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

// Advances the given position and velocity by time in seconds. Returns true if the motion was
// already done or if time remains after braking. Finishing exactly at the end of the step returns false.
bool unit_turn_motion_step(s_unit_motion const *motion, real time, real position, real velocity, real *out_velocity,
	real *out_position);

#endif

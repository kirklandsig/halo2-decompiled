/* Speed and acceleration limits smooth weapon sway, device movement and changes in aim. */

#ifndef MOTION_SMOOTHING_H
#define MOTION_SMOOTHING_H

#include "base_definitions.h"

union vector3f;

/* Advance position and velocity by time_step seconds. With wrapping enabled, the shorter distance around
   the interval sets the desired velocity. Return true only when snapping to the clamped target and
   setting velocity to zero. */
bool __fastcall real_approach_with_acceleration(
	real *position, real *velocity, real target, real time_step, real speed_limit, real acceleration_limit,
	bool wrap, real lo, real hi);

/* Turn forward toward target over time_step seconds. Carry angular_velocity (radians per second) into
   the next tick. If both limits are nonpositive, face the target immediately and stop turning. */
void __fastcall vector3f_turn_with_acceleration(
	vector3f *forward, vector3f const *target, real time_step, vector3f *angular_velocity,
	real speed_limit, real acceleration_limit);

#endif

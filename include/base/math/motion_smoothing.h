/* Moves a number or a direction toward its target with limits on speed and acceleration. This smooths
   weapon sway, device movement and changes in aim. */

#ifndef MOTION_SMOOTHING_H
#define MOTION_SMOOTHING_H

#include "base_definitions.h"

union vector3f;

/* Moves position toward target for time_step seconds and updates velocity, which the caller keeps for the next
   step. Returns true when it arrives: position is then the target, clamped to the interval from lo to hi, and
   velocity is zero. With wrap set, the interval is a circle and the shorter way around it counts. */
bool __fastcall real_approach_with_acceleration(
	real *position, real *velocity, real target, real time_step, real speed_limit, real acceleration_limit,
	bool wrap, real lo, real hi);

/* Turns forward toward target for time_step seconds. The caller keeps angular_velocity (radians per second) for
   the next tick. If neither limit is positive, forward becomes the target at once and the turn stops. */
void __fastcall vector3f_turn_with_acceleration(
	vector3f *forward, vector3f const *target, real time_step, vector3f *angular_velocity,
	real speed_limit, real acceleration_limit);

#endif

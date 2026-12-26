/* Ground forces, the drive and the parking brake change the vehicle's velocities each tick.
   The vehicle sets one bit per contact that slides or misses the ground. */

#ifndef VEHICLE_PHYSICS_STEP_H
#define VEHICLE_PHYSICS_STEP_H

#include "base_definitions.h"

struct s_vehicle_physics_state;
union vector3f;

/* Adds force and torque in world axes to the ground forces for one tick. Either may be NULL.
   Applies the parking brake to the resulting velocities, leaving vertical speed unchanged.
   When grip permits parking, braking (0 to 1) is the fraction of horizontal and angular velocity to remove.
   Deceleration is limited to 270 units per second squared and 18 radians per second squared. */
void __stdcall vehicle_apply_physics_step(
	long vehicle_index, s_vehicle_physics_state *state, real braking, vector3f const *force,
	vector3f const *torque);

#endif

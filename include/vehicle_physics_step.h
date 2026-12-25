/* The last part of a vehicle's physics step: turns the forces of the ground, of the drive and of the
   parking brake into new velocities, and notes which contacts do not grip. */

#ifndef VEHICLE_PHYSICS_STEP_H
#define VEHICLE_PHYSICS_STEP_H

#include "base_definitions.h"

struct s_vehicle_physics_state;
union vector3f;

/* Applies ground forces and optional force and torque for one tick. */
void __stdcall vehicle_apply_physics_step(
	long vehicle_index, s_vehicle_physics_state *state, real braking, vector3f const *force,
	vector3f const *torque);

#endif

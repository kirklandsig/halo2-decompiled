/* Fills the physics state of a vehicle at the start of its physics step: where the vehicle and its points
   are, how it moves, and which of its contacts brake or are destroyed. */

#ifndef VEHICLE_PHYSICS_SETUP_H
#define VEHICLE_PHYSICS_SETUP_H

struct s_vehicle_physics_state;

/* Returns false if the vehicle lacks a physics component or rigid body, or definition bit 0 is set. */
bool __stdcall vehicle_prepare_physics_state(s_vehicle_physics_state *state, long vehicle_index);

#endif

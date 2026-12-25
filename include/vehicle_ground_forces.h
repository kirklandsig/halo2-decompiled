/* The forces that the ground puts on a vehicle: the lift of its hover points and the support and friction
   of its contacts, such as wheels. */

#ifndef VEHICLE_GROUND_FORCES_H
#define VEHICLE_GROUND_FORCES_H

struct s_vehicle_physics_state;
union vector3f;

/* Adds up the forces and torques of all hover points and contacts into linear and angular, and pushes
   loose bodies that the vehicle stands on. */
bool __stdcall vehicle_compute_ground_forces(
	s_vehicle_physics_state *state, vector3f *linear, vector3f *angular);

#endif

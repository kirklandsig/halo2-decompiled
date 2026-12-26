/* Before the drive applies forces, the vehicle locates its hover points and wheels, checks for damage
   and moves its contact query box with the body. */

#ifndef VEHICLE_PHYSICS_SETUP_H
#define VEHICLE_PHYSICS_SETUP_H

struct s_vehicle_physics_state;

/* Returns false without filling state if the vehicle lacks a component or rigid body, or its tag
   disables the physics step. On success the drive still has to set steering and rolling speeds. */
bool __stdcall vehicle_prepare_physics_state(s_vehicle_physics_state *state, long vehicle_index);

#endif

/* Before the drive applies forces, the vehicle locates its hover points and wheels and checks for damage.
   The friction point spheres and the box that limits the hover and suspension rays move with the body. */

#ifndef VEHICLE_PHYSICS_SETUP_H
#define VEHICLE_PHYSICS_SETUP_H

struct s_vehicle_physics_state;

/* Fills state with the vehicle's motion and controls and the places and condition of its hover and friction
   points, and returns true. Returns false without filling state if the vehicle lacks a physics component or
   rigid body, or its tag disables the physics step. Missing markers use the first node's transform, so a
   missing hover marker still counts as active. Setup clears steering and rolling speeds for the drive to
   fill in. */
bool __stdcall vehicle_prepare_physics_state(s_vehicle_physics_state *state, long vehicle_index);

#endif

/* Gives an object new velocities in the game and in the physics, and wakes it when it has to move. */

#ifndef OBJECT_VELOCITY_CHANGE_H
#define OBJECT_VELOCITY_CHANGE_H

union vector3f;

#define k_object_wake_speed_squared 0.0001f

/* Sets the supplied velocities on the object and its movable physics bodies. */
void __stdcall object_change_velocities_and_wake(
	long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);

#endif

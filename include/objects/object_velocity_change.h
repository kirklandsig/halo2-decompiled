/* Changes an object's velocity, activates its physics bodies and wakes moving objects for a post-physics update. */

#ifndef OBJECT_VELOCITY_CHANGE_H
#define OBJECT_VELOCITY_CHANGE_H

#define k_object_wake_speed_squared 0.0001f

union vector3f;

/* Sets each supplied velocity on the object and its movable bodies, only the main body for vehicles.
   NULL leaves that velocity alone. A rotation lock prevents angular changes to the bodies.
   The host marks the supplied velocities for a network update if it owns the object's replication entity.
   Activates bodies in the world even at zero speed. A speed above 0.01 world units or radians per second
   also wakes the object and its parents and requests a post-physics update. */
void __stdcall object_change_velocities_and_wake(
	long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);

#endif

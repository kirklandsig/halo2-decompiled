/* Flying actors use four rays to steer around obstacles, slow down and push away from nearby surfaces. */

#ifndef ACTOR_FLIGHT_AVOIDANCE_H
#define ACTOR_FLIGHT_AVOIDANCE_H

#include "base_definitions.h"

union vector3f;

/* With uses_object_axes, the rays follow the object's facing and hits turn direction. */
bool __stdcall actor_flight_avoid_obstacles(
	long actor_index, long object_index, vector3f *direction, vector3f *avoidance_out,
	real *speed_scale_out, real *urgency_out, bool uses_object_axes);

#endif

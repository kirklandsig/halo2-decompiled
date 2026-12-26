/* Flying actors use four rays to steer around obstacles, slow down and push away from nearby surfaces. */

#ifndef ACTOR_FLIGHT_AVOIDANCE_H
#define ACTOR_FLIGHT_AVOIDANCE_H

#include "base_definitions.h"

union vector3f;

/* Checks four rays above, below and to either side of the object's center to set push, speed
   and turn urgency. The character must have vehicle settings for the object.
   Clearance is the distance to a hit minus the clearance radius. If any ray has less clearance
   than a tenth of the lookahead distance, return false, leave direction unchanged, set the
   speed scale to one and clear the push and urgency.
   With uses_object_axes, cast along the object's facing and turn direction in place. Otherwise cast along
   direction without changing it. The push is in object space. With no positive lookahead, set only urgency
   to zero and return true. */
bool __stdcall actor_flight_avoid_obstacles(
	long actor_index, long object_index, vector3f *direction, vector3f *avoidance_out,
	real *speed_scale_out, real *urgency_out, bool uses_object_axes);

#endif

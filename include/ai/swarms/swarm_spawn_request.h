/* Lets an effect launch a swarm from an object node or a point in the world. */

#ifndef SWARM_SPAWN_REQUEST_H
#define SWARM_SPAWN_REQUEST_H

#include "base_definitions.h"

struct transform4x3f;

/* Starts spawning a swarm for an effect immediately in the first free slot.
   Drops the request if all slots are busy.
   event_duration_ticks is the length of the effect's event. Only its low 16 bits count, read as a signed short.
   At one tick or less, asks for three creatures thrown in random directions. A longer event asks for one
   creature using the effect's yaw and pitch.
   The matrix is relative to the source node or in world space for source_object_index NONE.
   Speed limits are in world units per second. */
void __stdcall swarm_request_effect_spawn(
	long character_index, long event_duration_ticks, long source_object_index, long node_index, real minimum_speed,
	real maximum_speed, transform4x3f const *matrix);

#endif

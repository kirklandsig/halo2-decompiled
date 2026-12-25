/* The request of an effect to spawn the creatures of a swarm, which takes one of the five spawn slots. */

#ifndef SWARM_SPAWN_REQUEST_H
#define SWARM_SPAWN_REQUEST_H

#include "base_definitions.h"

struct transform4x3f;

/* Uses the first free slot to spawn a swarm at an object node or, without an object, in world space. Drops
   the request if all five slots are in use. */
void __stdcall swarm_request_effect_spawn(
	long character_index, long delay_ticks, long source_object_index, long node_index, real minimum_speed,
	real maximum_speed, transform4x3f const *matrix);

#endif

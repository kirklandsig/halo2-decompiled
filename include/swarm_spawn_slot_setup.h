/* Sets up a swarm for an effect, requests activation of its actor and records the source and launch
   settings in g_swarm_spawn_slots. */

#ifndef SWARM_SPAWN_SLOT_SETUP_H
#define SWARM_SPAWN_SLOT_SETUP_H

#include "base_definitions.h"

struct transform4x3f;

/* A delay of at most one tick requests three random throws. Longer delays request one creature facing
   along the effect. An invalid node or missing swarm leaves the slot untouched. The first creature in
   the chain launches forward at a random speed within the limits in world units per second. */
void __stdcall swarm_initialize_spawn_slot(
	long character_index, long delay_ticks, long source_object_index, long node_index, real minimum_speed,
	real maximum_speed, transform4x3f const *matrix, short slot_index);

#endif

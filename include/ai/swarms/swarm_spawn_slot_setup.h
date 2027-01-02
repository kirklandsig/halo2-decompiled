/* Sets up a swarm for an effect, requests activation of its actor and records the source and launch
   settings in g_swarm_spawn_slots. */

#ifndef SWARM_SPAWN_SLOT_SETUP_H
#define SWARM_SPAWN_SLOT_SETUP_H

#include "base_definitions.h"

struct transform4x3f;

/* Creates a swarm for an effect and saves in the slot where the effect launches creatures and how fast.
   Only the low 16 bits of event_duration_ticks and node_index count, as signed shorts. An event lasting at
   most one tick requests three random throws. Longer events request one creature using the effect's angles.
   The matrix is relative to the source object's node or in world coordinates if source_object_index is NONE.
   An invalid source node or missing swarm leaves the slot untouched. The last creature added goes to the
   front of the swarm's chain of creatures and gets a new forward velocity at a random speed within the limits
   in world units per second. */
void __stdcall swarm_initialize_spawn_slot(
	long character_index, long event_duration_ticks, long source_object_index, long node_index, real minimum_speed,
	real maximum_speed, transform4x3f const *matrix, short slot_index);

#endif

/* A burst of creature deaths can send the surviving swarm scattering. */

#ifndef SWARM_CREATURE_DEATH_H
#define SWARM_CREATURE_DEATH_H

#include "base_definitions.h"

/* Counts a creature's death toward scattering and reports damage to the swarm leader.
   Does both only if the creature has a swarm and a leader. Records the tick of death.
   The damage is one divided by the current swarm size. For a vehicle, damage type 9
   skips the gunner when assigning credit. Otherwise the gunner takes precedence over the driver. */
void __fastcall swarm_on_creature_death(long object_index, word damage_type, long attacker_index);

#endif

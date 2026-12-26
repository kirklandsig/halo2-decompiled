/* A burst of creature deaths can send the surviving swarm scattering. */

#ifndef SWARM_CREATURE_DEATH_H
#define SWARM_CREATURE_DEATH_H

#include "base_definitions.h"

/* For a creature with both swarm and leader, records the tick and counts a loss toward scattering.
   Reports damage of one divided by the current swarm size to the leader. For a vehicle, damage type 9
   skips the gunner when assigning credit. Otherwise the gunner takes precedence over the driver. */
void __fastcall swarm_on_creature_death(long object_index, word damage_type, long attacker_index);

#endif

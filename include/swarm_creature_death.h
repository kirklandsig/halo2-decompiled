/* What the death of one of its creatures means for a swarm. */

#ifndef SWARM_CREATURE_DEATH_H
#define SWARM_CREATURE_DEATH_H

#include "base_definitions.h"

/* Counts a loss toward scattering and reports damage of 1 divided by the swarm size to its actor. */
void __fastcall swarm_on_creature_death(long object_index, word damage_type, long attacker_index);

#endif

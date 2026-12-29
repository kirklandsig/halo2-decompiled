/* Reports the death of a swarm's creature to the actor that leads the swarm.
   A burst of deaths can send the surviving creatures scattering. */

#ifndef SWARM_CREATURE_DEATH_H
#define SWARM_CREATURE_DEATH_H

#include "base_definitions.h"

/* Counts a creature's death toward scattering and reports damage to the swarm leader.
   Also records the tick of death. Does nothing unless the creature has a swarm and a leader.
   The damage is one divided by the current swarm size. damage_type is one of the damage categories in damage.h.
   If the attacker is a vehicle, its gunner gets the credit, or its driver if there is no gunner.
   With _damage_category_driver_credit the gunner is left out. */
void __fastcall swarm_on_creature_death(long object_index, word damage_type, long attacker_index);

#endif

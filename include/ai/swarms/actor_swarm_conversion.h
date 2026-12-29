/* Revives a unit taken over by a swarm creature and assigns it a new actor. */

#ifndef ACTOR_SWARM_CONVERSION_H
#define ACTOR_SWARM_CONVERSION_H

/* Revive the unit and try to give it a new actor in the squad squad_index. The unit is the
   creature's parent, the dead body that the creature rides. An allied unit can keep its
   character, otherwise use the biped's reanimation character. Return the actor index or NONE.
   The unit revives even if creation fails. Without a squad, request activation immediately.
   If creation succeeds, ask the unit to hold the revival pose selected by animation_variant
   (0 or 1) for three seconds. */
long __fastcall actor_revive_ridden_body(short creature_team, long unit_index, short animation_variant,
	short squad_index);

#endif

/* Revives a unit taken over by a swarm creature and assigns it a new actor. */

#ifndef ACTOR_SWARM_CONVERSION_H
#define ACTOR_SWARM_CONVERSION_H

/* Revive the unit and try to give it a controller in squad_index. An allied unit can keep its
   character, otherwise use the biped's reanimation character. Return the actor index or NONE.
   The unit revives even if creation fails. Without a squad, request activation immediately. */
long __fastcall actor_initialize_parent(short creature_team, long unit_index, short animation_variant,
	short squad_index);

#endif

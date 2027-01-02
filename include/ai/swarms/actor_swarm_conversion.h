/* Revives the unit a swarm creature rides and tries to give it an actor. */

#ifndef ACTOR_SWARM_CONVERSION_H
#define ACTOR_SWARM_CONVERSION_H

/* Revive the unit and try to give it a new actor in the squad squad_index. The unit is the
   creature's dead parent. Keep its character if it has one and is on the creature's team
   or an allied team. Otherwise use the biped's reanimation character. Return the actor
   index or NONE. The unit revives even if creation fails. On success, request activation
   if there is no squad and ask the unit to hold the revival pose selected by
   animation_variant (0 or 1) for three seconds. */
long __fastcall actor_revive_ridden_body(short creature_team, long unit_index, short animation_variant,
	short squad_index);

#endif

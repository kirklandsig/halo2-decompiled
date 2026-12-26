/* Revives a unit taken over by a swarm creature and assigns it a new actor. */

#ifndef ACTOR_SWARM_CONVERSION_H
#define ACTOR_SWARM_CONVERSION_H

/* Revives the unit and returns its new actor index or NONE. */
long __fastcall actor_initialize_parent(short team, long unit_index, short animation_variant, short squad_index);

#endif

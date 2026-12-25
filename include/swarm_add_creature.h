/* Adds a creature to the chain controlled by a swarm's actor. */

#ifndef SWARM_ADD_CREATURE_H
#define SWARM_ADD_CREATURE_H

/* Puts a creature that has no swarm yet at the front of a swarm's chain and gives it the swarm's actor.
   Returns false if the creature is in a swarm already or something else controls it. */
bool __fastcall swarm_add_creature(long swarm_index, long object_index);

long __fastcall render_sort_type_from_flags(bool first, bool second);

#endif

/* Adds a creature to a swarm, a chain of creatures that one actor controls. */

#ifndef SWARM_ADD_CREATURE_H
#define SWARM_ADD_CREATURE_H

/* Puts a creature that has no swarm yet at the front of a swarm's chain and gives it the swarm's actor.
   Returns false unless the creature has swarm AI data with swarm_handle set to NONE. */
bool __fastcall swarm_add_creature(long swarm_handle, long object_index);

#endif

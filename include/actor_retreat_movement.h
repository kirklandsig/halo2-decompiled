/* The decision of a retreating actor (behavior type 0x3a) whether it needs another position to run to and
   whether the retreat goes on. */

#ifndef ACTOR_RETREAT_MOVEMENT_H
#define ACTOR_RETREAT_MOVEMENT_H

struct s_slot;

/* A missing destination or claim, or arriving while retreat is still required, calls for a new position. */
long __stdcall actor_behavior_retreat_move(long actor_index, s_slot *slot);

#endif

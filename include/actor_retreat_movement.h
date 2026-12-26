/* A retreating actor checks its claim on a safe position and searches again if the position is exposed. */

#ifndef ACTOR_RETREAT_MOVEMENT_H
#define ACTOR_RETREAT_MOVEMENT_H

struct s_slot;

/* Use the retreat route in the behavior slot. Return 0 if the threat is gone or the search has
   given up, otherwise 1. A forced retreat can require another move even after arrival. */
long __stdcall actor_behavior_retreat_move(long actor_index, s_slot *slot);

#endif

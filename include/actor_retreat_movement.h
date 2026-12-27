/* A retreating actor checks its claim on a safe position and searches again if the position is exposed. */

#ifndef ACTOR_RETREAT_MOVEMENT_H
#define ACTOR_RETREAT_MOVEMENT_H

struct s_slot;

/* Updates the retreating actor's destination and returns 1 while the retreat continues. Returns 0
   if both threat references are gone or the search has given up. Reaching safety still returns 1
   here. The behavior ends at its next evaluation. A forced retreat skips the exposure test and
   requires another position on arrival. */
long __stdcall actor_behavior_retreat_move(long actor_index, s_slot *slot);

#endif

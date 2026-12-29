/* A retreating actor checks its claim on a safe position and searches again if the position is exposed. */

#ifndef ACTOR_RETREAT_MOVEMENT_H
#define ACTOR_RETREAT_MOVEMENT_H

struct s_slot;

/* Updates the retreating actor's destination. Pass its retreat slot (s_retreat_slot_state).
   Returns 0 if the actor has neither a current threat nor a remembered threat actor, or if
   the search has given up. Otherwise returns 1, even on reaching safety. The behavior ends
   at its next evaluation after reaching safety.
   While route.forced_retreat_ticks is nonzero, the actor skips the exposure test and
   needs another position on arrival. */
long __stdcall actor_behavior_retreat_move(long actor_index, s_slot *slot);

#endif

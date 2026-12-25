/* When an actor in a ranged attack gives up its firing position for another one. */

#ifndef ACTOR_FIRING_POSITION_UPDATE_H
#define ACTOR_FIRING_POSITION_UPDATE_H

struct s_slot;

/* When path updates are allowed, a non-passenger can change firing positions to regain range or a clear
   shot. */
bool __stdcall actor_behavior_ranged_attack_move(long actor_index, s_slot *slot);

#endif

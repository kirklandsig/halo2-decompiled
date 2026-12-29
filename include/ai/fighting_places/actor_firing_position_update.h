/* When an actor in a ranged attack gives up its firing position for another one. */

#ifndef ACTOR_FIRING_POSITION_UPDATE_H
#define ACTOR_FIRING_POSITION_UPDATE_H

struct s_slot;

/* Keeps or changes position according to range, path and line of fire. A blocked shot from the destination
   requests a new search on the next path update. Returns false only if actor_choose_firing_position
   returns false. Passengers and actors without a path update return true without moving.
   Pass the ranged attack slot. Its local variables hold an s_actor_firing_position_state. */
bool __stdcall actor_behavior_ranged_attack_move(long actor_index, s_slot *slot);

#endif

/* The swarm steers its creatures each tick. A creature riding a dead biped can bring it back to life. */

#ifndef SWARM_UPDATE_H
#define SWARM_UPDATE_H

union point3f;

/* Clears the loss count once more than two seconds have passed since the last loss. Three passes steer all
   creatures, add wander, then apply the resulting orientations. */
void __stdcall swarm_update(long actor_index);

/* When the creature's animation ends, revives the dead biped it rides and tries to give it an actor
   in the leader's squad. If the leader has a clump, the new actor joins it and learns the leader's
   target if known. The swarm loses the creature even if actor creation fails. */
void __stdcall swarm_creature_convert_parent_unit(long object_index);

/* Consume a pending swarm launch and write its velocity once. Otherwise return false. */
bool __fastcall creature_get_pending_launch_velocity(long object_index, point3f *velocity);

/* A swarm creature can revive the dead biped it rides and try to give it an actor.
   The swarm removes the creature even if actor creation fails. The stance and set are ignored. */
void __fastcall creature_on_animation_end(long object_index, long active_stance, long current_set);

#endif

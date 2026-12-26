/* What a swarm does each tick, and what follows when the animation of a creature on a dead biped ends:
   the biped comes back to life. */

#ifndef SWARM_UPDATE_H
#define SWARM_UPDATE_H

union point3f;

/* Moves the creatures of the actor's swarm. Three passes steer all creatures, add wander, then apply the
   resulting orientations. Also clears the loss count once more than two seconds have passed since the last loss. */
void __stdcall swarm_update(long actor_index);

/* Revives the dead biped that the creature rides and tries to give the biped an actor in the leader's squad.
   If the leader belongs to a clump, a group of nearby actors of one team who share what they observe, the new
   actor joins it and learns the leader's target if known.
   The swarm loses the creature even if actor creation fails. */
void __stdcall swarm_creature_convert_parent_unit(long object_index);

/* Hands out the velocity of a creature's pending leap, once. Returns false if a swarm does not control the
   creature or no leap is pending. */
bool __fastcall creature_get_pending_launch_velocity(long object_index, point3f *velocity);

/* Called when the creature's requested animation ends. A swarm creature then goes through
   swarm_creature_convert_parent_unit. The stance and set are ignored. */
void __fastcall creature_on_animation_end(long object_index, long active_stance, long current_set);

#endif

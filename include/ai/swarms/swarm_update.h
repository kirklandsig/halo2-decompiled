/* Moves a swarm each tick, passes a pending leap velocity to a creature and revives a dead biped
   when the animation of the creature riding it ends. */

#ifndef SWARM_UPDATE_H
#define SWARM_UPDATE_H

union point3f;

/* Moves the creatures of the actor's swarm. Three passes steer all creatures, add wander, then apply the
   resulting orientations. Also clears recent_death_count once more than two seconds have passed since the
   last creature died. */
void __stdcall swarm_update(long actor_index);

/* Revives the dead biped that the creature rides and tries to give the biped an actor in the leader's squad.
   If the leader belongs to a clump, a group of nearby actors of one team who share what they observe,
   the new actor joins it. If the leader has a target, the game then tries to pass the leader's
   observation of that target to the new actor.
   If the creature belongs to a swarm, it leaves the swarm and is marked for deletion, even if actor creation
   fails. Does nothing unless the creature rides a dead biped. */
void __stdcall swarm_creature_convert_parent_unit(long object_index);

/* Returns true when it copies the creature's pending leap velocity and clears the pending request.
   Returns false if a swarm does not control the creature or no leap is pending. */
bool __fastcall creature_get_pending_launch_velocity(long object_index, point3f *velocity);

/* Lets a swarm creature revive the dead biped it rides when its requested animation ends.
   Calls swarm_creature_convert_parent_unit for swarm creatures. Ignores the mode and set. */
void __fastcall creature_on_animation_end(long object_index, long current_mode, long current_set);

#endif

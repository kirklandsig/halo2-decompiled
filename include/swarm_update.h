/* The swarm steers its creatures each tick. A creature riding a dead biped can bring it back to life. */

#ifndef SWARM_UPDATE_H
#define SWARM_UPDATE_H

/* Clears the loss count once more than two seconds have passed since the last loss. Three passes steer all
   creatures, add wander, then apply the resulting orientations. */
void __stdcall swarm_update(long actor_index);

/* Only acts on a creature riding a dead biped. The new actor can join the leader's squad and clump
   and learn its target. The swarm loses the creature even if actor creation fails. */
void __stdcall swarm_creature_convert_parent_unit(long object_index);

#endif

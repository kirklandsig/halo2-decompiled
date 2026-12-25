/* The launch of a creature that an effect has spawned. */

#ifndef SWARM_SPAWN_VELOCITY_H
#define SWARM_SPAWN_VELOCITY_H

/* Gives a creature a velocity straight ahead, at a random speed between the two of its spawn slot. */
void __fastcall swarm_launch_spawned_creature(short slot_index, long object_index);

#endif

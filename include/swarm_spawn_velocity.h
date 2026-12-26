/* The launch of a creature that an effect has spawned. */

#ifndef SWARM_SPAWN_VELOCITY_H
#define SWARM_SPAWN_VELOCITY_H

/* Sets object and physics velocity along the creature's forward axis at a random speed from the slot.
   For attached creatures the parent node rotates that axis into world space. Speeds above 0.01 world
   units per second request a late update for the creature and, if it is asleep, wake it and its parents. */
void __fastcall swarm_launch_spawned_creature(short slot_index, long object_index);

#endif

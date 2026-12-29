/* The launch of a creature that an effect has spawned. */

#ifndef SWARM_SPAWN_VELOCITY_H
#define SWARM_SPAWN_VELOCITY_H

/* Sets object and physics velocity along the creature's forward axis at a random speed from the launch
   slot in g_swarm_spawn_slots. For attached creatures the parent node rotates that axis into world space.
   Speeds above 0.01 world units per second wake the creature and, if it is asleep, its parents. They also
   request a late (post-physics) update for its topmost parent, or for the creature itself if unattached,
   provided that object is active. */
void __fastcall swarm_launch_spawned_creature(short slot_index, long object_index);

#endif

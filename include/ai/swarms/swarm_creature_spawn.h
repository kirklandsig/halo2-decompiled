/* Each creature joins its swarm with a starting position, facing and velocity based on the placement. */

#ifndef SWARM_CREATURE_SPAWN_H
#define SWARM_CREATURE_SPAWN_H

struct s_swarm_placement;

/* Creates one creature and adds it to the swarm. Returns its object index, or NONE on failure.
   A creature that cannot join the swarm is marked for deletion.
   k_swarm_spawn_use_angles_flag faces it along the placement's yaw and pitch, in radians. It takes priority
   over k_swarm_spawn_throw_flag, which throws the creature upward at 15 to 90 degrees and 2 to 3 world units
   per second while it faces level.
   With neither flag it gets a random heading, and each horizontal coordinate a random offset of up to half a
   world unit unless is_first marks the first spawn attempt. A zero variant lets the character choose. */
long __fastcall swarm_spawn_creature(
	long swarm_handle, long character_index, long object_definition_index,
	s_swarm_placement const *placement, bool is_first);

#endif

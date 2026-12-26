/* Each creature joins its swarm with a starting position, facing and velocity based on the placement. */

#ifndef SWARM_CREATURE_SPAWN_H
#define SWARM_CREATURE_SPAWN_H

struct s_swarm_placement;

/* Placement angles take priority over a throw pitched 15 to 90 degrees upward. With neither flag,
   the creature gets a random heading and all but the first get a horizontal offset. The character
   supplies the model variant unless placement overrides it. Returns the object index or NONE on failure.
   A creature that cannot join the swarm is marked for deletion. */
long __fastcall swarm_spawn_creature(
	long swarm_handle, long character_index, long object_definition_index,
	s_swarm_placement const *placement, bool is_first);

#endif

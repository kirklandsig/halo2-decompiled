/* Each creature joins its swarm with a starting position, facing and velocity based on the placement. */

#ifndef SWARM_CREATURE_SPAWN_H
#define SWARM_CREATURE_SPAWN_H

struct s_swarm_placement;

/* Returns the new creature's object index or NONE on failure. */
long __fastcall swarm_spawn_creature(
	long swarm_handle, long character_index, long object_definition_index,
	s_swarm_placement const *placement, bool is_first);

#endif

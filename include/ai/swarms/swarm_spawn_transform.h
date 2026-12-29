/* Builds the placement of a swarm that an effect spawns: at the effect's position, facing along the effect's
   forward axis. */

#ifndef SWARM_SPAWN_TRANSFORM_H
#define SWARM_SPAWN_TRANSFORM_H

struct transform4x3f;
struct s_actor_spawn_placement;

/* Returns true when it constructs a placement for one creature in the supplied storage.
   Uses the matrix's position and forward axis. With source_object_index NONE, uses world
   coordinates and ignores node_index. Otherwise the matrix is relative to the node.
   An out-of-range node leaves placement untouched and returns false. */
bool __fastcall swarm_build_spawn_placement(
	long source_object_index, short node_index, transform4x3f const *matrix,
	s_actor_spawn_placement *placement);

#endif

/* The place and the direction of a swarm that an effect spawns. */

#ifndef SWARM_SPAWN_TRANSFORM_H
#define SWARM_SPAWN_TRANSFORM_H

struct transform4x3f;
struct s_actor_spawn_placement;

/* Fills the placement of a single creature that faces the forward direction of matrix (spawn_flags 4).
   matrix is relative to a node of the object, or to the world if there is no object. */
bool __fastcall swarm_build_spawn_placement(
	long source_object_index, short node_index, transform4x3f const *matrix,
	s_actor_spawn_placement *placement);

#endif

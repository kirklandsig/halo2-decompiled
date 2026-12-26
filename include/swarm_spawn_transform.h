/* An effect places a creature facing along its forward axis. */

#ifndef SWARM_SPAWN_TRANSFORM_H
#define SWARM_SPAWN_TRANSFORM_H

struct transform4x3f;
struct s_actor_spawn_placement;

/* Builds a placement for one creature from a node-relative matrix, or a world matrix when the source
   is NONE. Returns false and leaves placement untouched if the node is out of range. */
bool __fastcall swarm_build_spawn_placement(
	long source_object_index, short node_index, transform4x3f const *matrix,
	s_actor_spawn_placement *placement);

#endif

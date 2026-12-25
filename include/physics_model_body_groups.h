/* Sorts the rigid bodies of an object's physics model by the node they belong to, leaving out those of
   region permutations the object does not show, and finds which body of the object's physics component
   moves each node. */

#ifndef PHYSICS_MODEL_BODY_GROUPS_H
#define PHYSICS_MODEL_BODY_GROUPS_H

struct s_physics_node_body_lists;
struct s_list_rigid_bodies;

/* Sorts the indices of the physics model's rigid bodies by node. Unless include_inactive_bodies is set, only the
   bodies of the object's active region permutations are listed. */
s_physics_node_body_lists *__fastcall physics_model_build_node_body_lists(
	s_physics_node_body_lists *lists, long object_index, bool include_inactive_bodies);

/* Finds which rigid body of the object's physics component moves each node of the physics model; NONE for
   a node that no body moves. */
s_list_rigid_bodies *__fastcall havok_component_map_node_bodies(
	long object_index, s_list_rigid_bodies *rigid_bodies);

#endif

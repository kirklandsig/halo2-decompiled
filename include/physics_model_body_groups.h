/* How a model's rigid bodies are grouped by node and which simulated body drives each node
   after the game combines linked bodies. */

#ifndef PHYSICS_MODEL_BODY_GROUPS_H
#define PHYSICS_MODEL_BODY_GROUPS_H

struct s_physics_node_body_lists;
struct s_list_rigid_bodies;

/* Returns lists filled in model order, with a separate list for bodies without a node.
   Skips inactive region permutations unless requested. With no physics model the node count is zero. */
s_physics_node_body_lists *__fastcall physics_model_build_node_body_lists(
	s_physics_node_body_lists *lists, long object_index, bool include_inactive_bodies);

/* Returns rigid_bodies with the last component body seen for each node, or NONE if no body
   drives it. Bodies without a node share the unlisted slot. A missing model gives a count of zero. */
s_list_rigid_bodies *__fastcall havok_component_map_node_bodies(
	long object_index, s_list_rigid_bodies *rigid_bodies);

#endif

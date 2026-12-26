/* How a model's rigid bodies are grouped by node and which simulated body drives each node
   after the game combines linked bodies. */

#ifndef PHYSICS_MODEL_BODY_GROUPS_H
#define PHYSICS_MODEL_BODY_GROUPS_H

struct s_physics_node_body_lists;
struct s_list_rigid_bodies;

/* Returns lists filled with model body indices in model order. Bodies without a node go in unlisted.
   Skips inactive region permutations unless requested. With no model or physics model, sets only
   lists->count to zero. */
s_physics_node_body_lists *__fastcall physics_model_build_node_body_lists(
	s_physics_node_body_lists *lists, long object_index, bool include_inactive_bodies);

/* Returns rigid_bodies with the last component body index seen for each node, or NONE if no body
   drives it. Bodies without a node share the unlisted slot. With no model or physics model, sets
   count to zero and unlisted to NONE, leaving the node slots untouched. */
s_list_rigid_bodies *__fastcall havok_component_map_node_bodies(
	long object_index, s_list_rigid_bodies *rigid_bodies);

#endif

/* How a model's rigid bodies are grouped by node and which simulated body drives each node
   after the game combines linked bodies. */

#ifndef PHYSICS_MODEL_BODY_GROUPS_H
#define PHYSICS_MODEL_BODY_GROUPS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	k_maximum_bodies_per_node = 0x40,
	k_maximum_physics_model_nodes = 256,
	k_node_mask_dword_count = k_maximum_physics_model_nodes / 32,
	k_physics_unlisted_body_group = k_maximum_physics_model_nodes,
	k_physics_body_group_count = k_maximum_physics_model_nodes + 1
};

// Each entry is an index into the physics model, before bodies are combined.
struct s_physics_node_body_list
{
	byte body_indices[k_maximum_bodies_per_node];
	long count;
};

// Bodies without a node share the extra list. The lists store unsigned bytes.
// damage_node_body_index reads each byte as a signed char.
struct s_physics_node_body_lists
{
	long node_count;
	s_physics_node_body_list lists[k_maximum_physics_model_nodes];
	s_physics_node_body_list unlisted;
};

CHECK_SIZE(s_physics_node_body_list, 0x44);
CHECK_SIZE(s_physics_node_body_lists, 0x4448);

/* Body assembly reads the indices in s_physics_node_body_lists as signed chars and
   addresses the unlisted bodies as one more element of lists. */
struct s_physics_body_group
{
	char body_indices[k_maximum_bodies_per_node];
	long count;
};

struct s_physics_body_groups
{
	long node_count;
	s_physics_body_group lists[k_physics_body_group_count];
};

/* Each node maps to a body index or NONE. The unlisted entry covers bodies without a node. */
struct s_list_rigid_bodies
{
	long node_count;
	char bodies[k_maximum_physics_model_nodes];
	char unlisted;
};

/* Returns lists filled with model body indices in model order. Bodies without a node go in unlisted.
   Skips inactive region permutations unless requested. With no model or physics model, sets only
   lists->node_count to zero. */
s_physics_node_body_lists *__fastcall physics_model_build_node_body_lists(
	s_physics_node_body_lists *lists, long object_index, bool include_inactive_bodies);

/* Returns rigid_bodies with the last component body index seen for each node, or NONE if no body
   drives it. Bodies without a node share the unlisted slot. With no model or physics model, sets
   node_count to zero and unlisted to NONE, leaving the node slots untouched. */
s_list_rigid_bodies *__fastcall havok_component_map_node_bodies(
	long object_index, s_list_rigid_bodies *rigid_bodies);

#endif

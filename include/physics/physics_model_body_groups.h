/* How a model's rigid bodies are grouped by node and which simulated body drives each node
   after the game combines linked bodies. A node is a moving part of the model.
   Start at physics_model_build_node_body_lists for the groups and at physlib_component_map_node_bodies for the
   simulated bodies. */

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

// The bodies of one node, as indices of the physics model's rigid bodies before the game combines them.
struct s_physics_node_body_list
{
	byte body_indices[k_maximum_bodies_per_node];
	long count;
};

// The bodies of every node of a model. Bodies without a node share the list unlisted. The lists store unsigned
// bytes. damage_node_body_index reads each byte as a signed char.
struct s_physics_node_body_lists
{
	long node_count;
	s_physics_node_body_list lists[k_maximum_physics_model_nodes];
	s_physics_node_body_list unlisted;
};

CHECK_SIZE(s_physics_node_body_list, 0x44);
CHECK_SIZE(s_physics_node_body_lists, 0x4448);

/* The same two records as body assembly reads them (physics_model_body_assembly.cpp): the indices are signed chars,
   and the unlisted bodies are one more element of lists, k_physics_unlisted_body_group. */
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

/* Which simulated body drives each node, or NONE. A value is an index into the rigid bodies of the object's
   physics component, not into the physics model as in the lists above.
   unlisted stands for the bodies without a node. */
struct s_node_component_bodies
{
	long node_count;
	char bodies[k_maximum_physics_model_nodes];
	char unlisted;
};

/* Sorts the indices of the physics model's rigid bodies by node into lists and returns it. Each list keeps the
   order of the model. Bodies without a node go in unlisted. Skips the bodies of inactive region permutations unless
   include_inactive_bodies is set. With no model or physics model, sets only lists->node_count to zero. */
s_physics_node_body_lists *__fastcall physics_model_build_node_body_lists(
	s_physics_node_body_lists *lists, long object_index, bool include_inactive_bodies);

/* Finds the simulated body that drives each node, writes them to node_bodies and returns it. If several drive a
   node, the last one counts. A node without a body gets NONE. Bodies without a node share the unlisted slot.
   With no model or physics model, sets node_count to zero and unlisted to NONE, leaving the node slots untouched. */
s_node_component_bodies *__fastcall physlib_component_map_node_bodies(
	long object_index, s_node_component_bodies *node_bodies);

#endif

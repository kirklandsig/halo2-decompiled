/* Creating the rigid bodies of a physics component: one body for a group of shapes of a physics model, and
   the single body that a character walks or lies with. */

#ifndef HAVOK_COMPONENT_BODY_CREATION_H
#define HAVOK_COMPONENT_BODY_CREATION_H

#include "base_definitions.h"

struct s_havok_component;
struct s_physics_model_owner;
struct s_physics_body_groups;
struct s_havok_model_body_result;

/* Combines bodies from a node and eligible linked nodes, marking visited nodes. NONE selects bodies
   without a node. An empty group returns false. The highest body level helps select the collision
   layer. */
bool __fastcall havok_component_build_model_body(
	s_havok_component *component, s_physics_model_owner *owner, char const *motion_kinds, bool uses_sweep,
	long node_index, long *highest_level, dword *visited_nodes, s_physics_body_groups *body_groups,
	s_havok_model_body_result *result);

/* Builds a rotation-locked character body that tracks contacts. Only fallen characters have friction.
   Physics flag bit 6 forces layer 10 for both states. Bit 5 skips body creation altogether. */
void __stdcall havok_component_add_character_body(
	s_havok_component *component, void *character_physics, byte *physics_state, long living_layer,
	long fallen_layer, bool is_crouched, bool is_fallen);

#endif

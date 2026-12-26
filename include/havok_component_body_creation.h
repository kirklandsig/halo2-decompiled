/* Combining a model's shapes into rigid bodies and choosing a single shape for a living or fallen character. */

#ifndef HAVOK_COMPONENT_BODY_CREATION_H
#define HAVOK_COMPONENT_BODY_CREATION_H

#include "base_definitions.h"

struct s_havok_component;
struct s_physics_model_owner;
struct s_physics_body_groups;
struct s_havok_model_body_result;

/* Groups a node with linked nodes and marks them in visited_nodes. NONE selects bodies without a node.
   The first model body supplies the motion kind unless the group is anchored. The highest level helps
   select the layer. Returns false without filling result if the group has no shape. */
bool __fastcall havok_component_build_model_body(
	s_havok_component *component, s_physics_model_owner *owner, char const *motion_kinds, bool uses_sweep,
	long node_index, long *highest_level, dword *visited_nodes, s_physics_body_groups *body_groups,
	s_havok_model_body_result *result);

/* Creates a rotation-locked body on the living or fallen layer. Only fallen bodies have friction.
   Physics flag bit 6 forces layer 10 for both. Bit 5 clears the main body index and skips creation.
   In modes 4 and 5 the body follows the animation point in physics_state. */
void __stdcall havok_component_add_character_body(
	s_havok_component *component, void *character_physics, byte *physics_state, long living_layer,
	long fallen_layer, bool is_crouched, bool is_fallen);

#endif

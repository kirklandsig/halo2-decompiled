/* Combining a model's shapes into rigid bodies and choosing a single shape for a living or fallen character. */

#ifndef HAVOK_COMPONENT_BODY_CREATION_H
#define HAVOK_COMPONENT_BODY_CREATION_H

#include "base_definitions.h"

struct s_havok_component;
struct s_biped_movement;
struct s_physics_model_owner;
struct s_physics_body_groups;
struct s_havok_sweep_body_view;

enum { k_maximum_model_rigid_bodies = 64 };
#define k_havok_component_ignores_surface_velocity_flag 0x40000

// A body built from a physics model, and the model's bodies it stands for.
struct s_havok_model_body_result
{
	s_havok_sweep_body_view *rigid_body;
	char model_body_indices[k_maximum_model_rigid_bodies];
	long model_body_count;
	bool can_record_impacts;
};

/* Groups a node with linked nodes and marks them in the visited_nodes bit vector. NONE selects bodies
   without a node. motion_kinds is indexed by model body. The first body sets the motion unless a
   world link fixes the group. Writes the group's highest body level to highest_level, which helps
   select the collision layer for crates. Returns false without filling result for an empty group. */
bool __fastcall havok_component_build_model_body(
	s_havok_component *component, s_physics_model_owner *owner, char const *motion_kinds, bool uses_sweep,
	long node_index, long *highest_level, dword *visited_nodes, s_physics_body_groups *body_groups,
	s_havok_model_body_result *result);

/* Creates a rotation-locked body on the living or fallen layer. Only fallen bodies have friction.
   Physics flag bit 6 forces layer 10 for both. Bit 5 clears the main body index and skips creation.
   physics_state starts at the physics mode. In modes 4 and 5 the body follows the point at +0x10
   and skips the sweep. Byte +0x23 selects the fallen sphere. is_crouched selects the living shape. */
void __stdcall havok_component_add_character_body(
	s_havok_component *component, s_biped_movement *character_physics, byte *physics_state, long living_layer,
	long fallen_layer, bool is_crouched, bool is_fallen);

#endif

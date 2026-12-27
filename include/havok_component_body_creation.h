/* Combining a model's shapes into rigid bodies and choosing a single shape for a living or fallen character. */

#ifndef HAVOK_COMPONENT_BODY_CREATION_H
#define HAVOK_COMPONENT_BODY_CREATION_H

#include "base_definitions.h"

struct s_havok_component;
struct s_biped_movement;
struct s_physics_model_owner;
struct s_physics_body_groups;
class hkRigidBody;

enum { k_maximum_model_rigid_bodies = 64 };
#define k_havok_component_ignores_surface_velocity_flag 0x40000

/* The layer of a fallen character. All bodies in it share one filter group and pass through each other.
   A macro to match the original's code. */
#define _havok_collision_layer_biped_fallen 10

// A body built from a physics model, and the model's bodies it stands for.
struct s_havok_model_body_result
{
	hkRigidBody *rigid_body;
	char model_body_indices[k_maximum_model_rigid_bodies];
	long model_body_count;
	bool can_record_impacts;
};

/* Returns true when it builds one rigid body for a group of model bodies and fills result.
   The caller supplies the s_physics_node_matrices filled by object_model_bind_transforms
   as owner. It provides the physics model, the object's root pose and its node transforms.
   The caller supplies the active model bodies grouped by node in body_groups.
   Each list holds indices into the physics model. The extra list holds bodies without a node.
   The group starts at node_index and follows links that still hold bodies together after damage.
   NONE selects bodies without a node. The caller clears visited_nodes once for the whole model
   and starts each new group at an unvisited node. The walk marks each node it reaches that has
   bodies. It skips neighbors already marked.
   motion_kinds is indexed by model body. The first body supplies the requested motion unless
   a world link fixes the group. The object's fixed-motion flag can also force fixed motion.
   Writes the group's highest body level to highest_level, which helps select the collision
   layer for crates. uses_sweep requests a sweep for a movable body. The sweep tests
   the space the body crosses during one physics step.
   Returns false without filling result for an empty group. */
bool __fastcall havok_component_build_model_body(
	s_havok_component *component, s_physics_model_owner *owner, char const *motion_kinds, bool uses_sweep,
	long node_index, long *highest_level, dword *visited_nodes, s_physics_body_groups *body_groups,
	s_havok_model_body_result *result);

/* Creates a rotation-locked body on the living or fallen layer. Only fallen bodies have friction.
   Physics flag bit 6 forces layer 10 for both. Bit 5 clears the main body index and skips creation.
   physics_state points to the character's s_character_motion_header and the state of its physics mode
   after it. While an animation moves the character, the body follows the point in that state and skips
   the sweep.
   A fallen character's state selects its sphere. is_crouched selects the living shape. */
void __stdcall havok_component_add_character_body(
	s_havok_component *component, s_biped_movement *character_physics, byte *physics_state, long living_layer,
	long fallen_layer, bool is_crouched, bool is_fallen);

#endif

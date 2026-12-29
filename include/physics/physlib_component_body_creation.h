/* Builds the rigid bodies of a physics component, the record that links a game object to its bodies.
   physlib_component_build_model_body makes one body from a group of linked bodies in a physics model.
   physlib_component_add_character_body makes the single body of a living or fallen character. */

#ifndef PHYSLIB_COMPONENT_BODY_CREATION_H
#define PHYSLIB_COMPONENT_BODY_CREATION_H

#include "base_definitions.h"

struct s_physlib_component;
struct s_biped_movement;
struct s_physics_model_owner;
struct s_physics_body_groups;
class c_physlib_rigid_body_view;

/* The room for the bodies of one physics model. The console never checks this limit. */
enum { k_maximum_model_rigid_bodies = 64 };

/* The mask of ignores_surface_velocity in s_physlib_component. Moving surfaces do not push its bodies. */
#define k_physlib_component_ignores_surface_velocity_flag 0x40000

/* The collision layer that decides what the single body of a fallen biped can touch.
   Bodies in this layer share a filter group and pass through each other.
   Not every fallen character is in it. A frozen biped that skips the model requests layer 11
   (_collision_layer_biped_depleted). If the model yields no bodies, it requests layer 10 instead.
   A creature stays in its own layer. Flag bit 6 of the character's physics settings puts
   the character in layer 10 in any case, even while it lives.
   This is a macro to match the original's code. */
#define _physlib_collision_layer_biped_fallen 10

/* The collision layer that replaces any other when a physics model asks for it. Its bodies can touch those of
   layer 1 (_collision_layer_fixed) and of this layer unless their filter groups rule it out.
   They pass through every other layer the game uses.
   This is a macro so that the body factory chooses between plain numbers, which matches the original's code. */
#define _collision_layer_override 2

// A body built from a physics model, and the model's bodies it stands for.
struct s_physlib_model_body_result
{
	c_physlib_rigid_body_view *rigid_body;
	char model_body_indices[k_maximum_model_rigid_bodies];
	long model_body_count;
	bool can_record_impacts; // At least one selected body in this group allows impacts, the records behind contact sounds.
};

/* Builds one rigid body for a group of linked model bodies, fills result and returns true.
   An empty group returns false and leaves result and highest_level unchanged. A caller that reads
   highest_level afterward has to set it first.
   The caller supplies the s_physics_node_matrices filled by object_model_bind_transforms
   as owner. It provides the physics model, the object's root pose and its node transforms.
   The caller supplies the active model bodies grouped by node in body_groups.
   Each list holds indices into the physics model. The extra list holds bodies without a node.
   The group starts at node_index and follows links that still hold after damage.
   A link with constraints needs one that is flagged to hold its nodes together and not loosened,
   and one that is neither loosened nor broken. The two can differ. A link without constraints
   holds if neither node's first body is fixed.
   A node_index of NONE starts with the bodies without a node. Clear visited_nodes once per model and
   start each group at an unvisited node. The walk marks nodes that have bodies. It skips neighbors without
   bodies, marked neighbors and those whose first body is keyframed, which means that it follows a prescribed motion.
   The starting node can have a keyframed first body.
   motion_kinds holds one e_physlib_motion_kind (physlib_motion_kinds.h) for each model body.
   A model body can name a replacement, which the walk selects in its
   place while the component's phantoms, volumes that track what overlaps them, are inactive.
   Link tests use the original indices even then.
   The first selected body, which can be a replacement, supplies the motion unless a world link or the
   object's fixed-motion flag fixes the group. highest_level receives the highest level among
   the selected bodies. A level is a number that each model body carries. It selects the collision
   layer of a crate that is not fixed: low up to 1, high from 5 and middle between them, unless a flag of
   the first selected body overrides the layer.
   uses_sweep requests a test of the space a movable body crosses in one physics step. */
bool __fastcall physlib_component_build_model_body(
	s_physlib_component *component, s_physics_model_owner *owner, char const *motion_kinds, bool uses_sweep,
	long node_index, long *highest_level, dword *visited_nodes, s_physics_body_groups *body_groups,
	s_physlib_model_body_result *result);

/* Creates a rotation-locked body on the living or fallen layer and adds it to the component as its main body.
   Only fallen bodies have friction. Moving surfaces do not push a living character.
   The function first sets or clears the component flag for that, in every case. Flag bit 5 of character_movement_settings
   then sets the main body index to NONE and ends it without a body. Bit 6 forces layer 10 for living and
   fallen alike.
   physics_state points to the character's s_character_motion_header followed by its
   mode state. In animation and vertical animation modes, the body follows the point
   in that state and skips the sweep.
   A fallen character's state selects its sphere. is_crouched selects the living shape. */
void __stdcall physlib_component_add_character_body(
	s_physlib_component *component, s_biped_movement *character_movement_settings, byte *physics_state,
	long living_layer, long fallen_layer, bool is_crouched, bool is_fallen);

#endif

/* The game combines bodies that still move together after damage loosens or breaks joints.
   It builds a collision shape, mass and inertia for each group. The object's kind and the
   group's motion help choose a collision layer that determines what the group can hit. */

#ifndef PHYSICS_MODEL_BODY_ASSEMBLY_H
#define PHYSICS_MODEL_BODY_ASSEMBLY_H

#include "base_definitions.h"
#include "physics_model_blocks.h"
#include "havok_components.h"

/* The collision layer determines which other bodies a simulated body can hit. */
enum
{
	_collision_layer_fixed = 1,
	_collision_layer_crate_mid_level = 3,
	_collision_layer_crate_low_level = 4,
	_collision_layer_crate_high_level = 5,
	_collision_layer_machine = 6,
	_collision_layer_machine_no_level = 7,
	_collision_layer_machine_keyframed = 8,
	_collision_layer_biped = 9,
	_collision_layer_biped_depleted = 11,
	_collision_layer_vehicle = 12,
	_collision_layer_vehicle_no_level = 14
};

/* The highest body level in a nonfixed crate group selects its collision layer.
   Levels up to the first limit select the low layer. Levels at or above the second select
   the high layer. Levels between them select the middle layer.
   Actors ignore a crate as an obstacle if all its bodies are at or below the first limit.
   For scenery with a physics model, a permutation can supply a collision shape only if
   its first body is above the first limit. */
enum { k_maximum_low_body_level = 1, k_minimum_high_body_level = 5 };

struct s_havok_component;
struct s_physics_model_owner;
class c_havok_reference_counted;
struct s_physics_body_groups;
struct hkVector4;
struct hkRotation;

/* One rigid body in the physics model tag. Shape construction replaces its key with a pointer.
   The active region permutation (the model variant selected for that part) determines whether
   the object uses this body. A phantom is a volume that tracks what overlaps it. */
struct s_physics_rigid_body
{
	short node_index; /* NONE places the body relative to the object itself. */
	short region;
	short permutation;
	byte unknown06[0x18 - 6];
	union
	{
		/* On the first body, bit 1 forces the group onto the override layer (2).
		   This layer ignores collisions with bipeds, vehicles, crates, machines and creatures.
		   Bit 3 lets vehicles and movable machines pass through objects on the fixed collision
		   layer, including level geometry. Bit 2 suppresses impact recording.
		   Bit 4 marks the body to track for carrier motion. Bit 5 enables replacement. */
		byte flags;
		word flags_word;
	};
	/* Modes 0 through 3 let the body move freely. Mode 4 is keyframed, so the body follows
	   prescribed motion. Mode 5 keeps it fixed. Adding 2 gives the motion kind before the
	   object's overrides. */
	short simulation_mode;
	short replacement; /* Body index to substitute when phantoms are inactive. */
	short level; /* Highest level in a crate group selects its collision layer. */
	byte unknown20[4];
	real linear_drag;
	real angular_drag;
	byte unknown2c[0x38 - 0x2c];
	union
	{
		s_physics_model_shape_key shape_key;
		void *shape;
	};
	real mass;
	hkVector4 center; /* Center of mass in the body frame. */
	hkRotation inertia;
	byte unknown80[0xe];
	byte phantom_flags; /* Bit 0 marks a body with a phantom. */
	byte unknown8f;
};
CHECK_SIZE(s_physics_rigid_body, 0x90);
CHECK_OFFSET(s_physics_rigid_body, region, 2);
CHECK_OFFSET(s_physics_rigid_body, permutation, 4);
CHECK_OFFSET(s_physics_rigid_body, flags, 0x18);
CHECK_OFFSET(s_physics_rigid_body, flags_word, 0x18);
CHECK_OFFSET(s_physics_rigid_body, simulation_mode, 0x1a);
CHECK_OFFSET(s_physics_rigid_body, replacement, 0x1c);
CHECK_OFFSET(s_physics_rigid_body, level, 0x1e);
CHECK_OFFSET(s_physics_rigid_body, linear_drag, 0x24);
CHECK_OFFSET(s_physics_rigid_body, angular_drag, 0x28);
CHECK_OFFSET(s_physics_rigid_body, shape_key, 0x38);
CHECK_OFFSET(s_physics_rigid_body, shape, 0x38);
CHECK_OFFSET(s_physics_rigid_body, mass, 0x3c);
CHECK_OFFSET(s_physics_rigid_body, center, 0x40);
CHECK_OFFSET(s_physics_rigid_body, inertia, 0x50);
CHECK_OFFSET(s_physics_rigid_body, phantom_flags, 0x8e);

/* Chooses the collision layer for a group of bodies from its motion and the kind of object it belongs to.
   Fixed vehicles use the vehicle layer and other fixed objects use the fixed layer.
   Otherwise bipeds use their body depletion state, vehicles and machines use the first body's
   flags, and keyframed machines have their own layer. Crates use the group's highest level,
   low through 1, middle from 2 through 4 and high from 5 up. */
long __fastcall havok_component_select_collision_layer(
	s_havok_component *component, long motion_kind, s_physics_model_owner *owner, long level,
	long rigid_body_index);

/* Builds the shape, mass and inertia of the bodies that move together starting at node_index.
   NONE selects bodies without a node. Writes the model body indices after any replacements.
   The caller supplies room in body_indices for up to 64 model bodies. The walk does not check
   the limit. The caller clears visited_nodes once for the model and starts each group at an
   unvisited node.
   The walk marks each node it reaches that has bodies. It skips visited neighbors and neighbors
   whose first body is keyframed. It skips those two tests for the starting node.
   motion_kinds has one entry per model body.
   A link without constraints joins nodes only if neither first body is fixed.
   A constrained link needs a constraint whose flag lets it hold the nodes together and
   that damage has not loosened. It also needs a constraint that damage has neither
   loosened nor broken. The two constraints can be different.
   Such a link to the world sets anchored_to_world. The group can record impacts if any member can.
   Returns a reference to the single shape or a new list. Mass, center and inertia use the first
   body's frame. An empty group returns NULL and leaves mass, center, inertia and highest_level alone.
   The caller clears has_phantom before the call. A phantom on any member sets it. */
c_havok_reference_counted *__stdcall physics_model_build_group_shape(
	s_havok_component *component, s_physics_model_owner *owner, char const *motion_kinds, char *body_indices,
	long *body_count, s_physics_body_groups *groups, long node_index, dword *visited_nodes, real *mass,
	hkVector4 *center, hkRotation *inertia, bool *anchored_to_world,
	long *highest_level, bool *can_record_impacts, bool *has_phantom);

#endif

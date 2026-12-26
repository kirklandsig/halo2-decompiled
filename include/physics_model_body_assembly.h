/* Joins the rigid bodies of an object's physics model into the bodies that are simulated: which links
   between nodes still hold after damage, which bodies they connect, the shape and mass of each
   connected group, and the layer it collides in. */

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

struct s_havok_component;
struct s_physics_model_owner;
class c_havok_reference_counted;
struct s_physics_body_groups;
struct hkVector4;
struct hkRotation;

/* One rigid body in the physics model tag. Shape construction replaces its key with a pointer.
   The active region permutation determines whether the object uses this body. */
struct s_physics_rigid_body
{
	short node_index; /* NONE places the body relative to the object itself. */
	short region;
	short permutation;
	byte unknown06[0x18 - 6];
	union
	{
		/* Bit 2 suppresses impact recording, bit 3 disables level collision, bit 5 enables replacement. */
		byte flags;
		word flags_word;
	};
	short simulation_mode; /* 0 through 3 movable, 4 keyframed, 5 fixed, before object overrides. */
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

/* Fixed vehicles use the vehicle layer and other fixed objects use the fixed layer. Otherwise
   the object type, motion and first body's flags select the layer. Only crates use level. */
long __fastcall havok_component_select_collision_layer(
	s_havok_component *component, long motion_kind, s_physics_model_owner *owner, long level,
	long rigid_body_index);

/* Collects linked bodies from node_index (NONE for bodies without a node), recording their indices
   and marking visited nodes. Returns NULL for an empty group, a reference to the single shape or a list.
   Mass, center and inertia use the first body's frame. The group can record impacts if any member can.
   The caller clears has_phantom before the call. A phantom on any member sets it. */
c_havok_reference_counted *__stdcall physics_model_build_group_shape(
	s_havok_component *component, s_physics_model_owner *owner, char const *motion_kinds, char *body_indices,
	long *body_count, s_physics_body_groups *groups, long node_index, dword *visited_nodes, real *mass,
	hkVector4 *center, hkRotation *inertia, bool *anchored_to_world,
	long *highest_level, bool *can_record_impacts, bool *has_phantom);

#endif

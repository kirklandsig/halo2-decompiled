/* Joins the rigid bodies of an object's physics model into the bodies that are simulated: which links
   between nodes still hold after damage, which bodies they connect, the shape and mass of each
   connected group, and the layer it collides in. */

#ifndef PHYSICS_MODEL_BODY_ASSEMBLY_H
#define PHYSICS_MODEL_BODY_ASSEMBLY_H

#include "base_definitions.h"
#include "physics_model_blocks.h"
#include "havok_components.h"

struct s_havok_component;
struct s_physics_model_owner;
class c_havok_reference_counted;
struct s_physics_body_groups;
struct hkVector4;
struct hkRotation;

/* Before construction the shape is a key. Construction replaces it with the resolved pointer. */
struct s_physics_rigid_body
{
	short node_index;
	short region;
	short permutation;
	byte unknown06[0x18 - 6];
	union { byte flags; word flags_word; };
	byte unknown1a[2];
	short replacement;
	short level;
	byte unknown20[4];
	real linear_drag;
	real angular_drag;
	byte unknown2c[0x38 - 0x2c];
	union { s_physics_model_shape_key shape_key; void *shape; };
	real mass;
	hkVector4 center;
	hkRotation inertia;
	byte unknown80[0xe];
	byte phantom_flags;
	byte unknown8f;
};
CHECK_SIZE(s_physics_rigid_body, 0x90);
CHECK_OFFSET(s_physics_rigid_body, region, 2);
CHECK_OFFSET(s_physics_rigid_body, permutation, 4);
CHECK_OFFSET(s_physics_rigid_body, flags, 0x18);
CHECK_OFFSET(s_physics_rigid_body, flags_word, 0x18);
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

/* The layers of the physics: which bodies collide with each other */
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

/* Fixed bodies (kind 7) use layer 12 for vehicles and 1 for all other objects. */
long __fastcall havok_component_select_collision_layer(
	s_havok_component *component, long kind, s_physics_model_owner *owner, long level,
	long rigid_body_index);

/* Returns NULL for an empty group or the original shape for a single body. */
c_havok_reference_counted *__stdcall physics_model_build_group_shape(
	s_havok_component *component, s_physics_model_owner *owner, char const *kinds, char *output,
	long *output_count, s_physics_body_groups *groups, long current, dword *visited, real *mass,
	hkVector4 *center, hkRotation *inertia, bool *anchored_to_world, long *maximum, bool *can_record_impacts, bool *has_phantom);

#endif

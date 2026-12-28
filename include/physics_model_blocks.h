/* The physics model tag maps an object's nodes to rigid bodies, links and joints.
   Each body names its collision shape by a block type and an index within that block.
   Shapes also name materials. A material can select the rules for a phantom, a volume
   that tracks overlapping objects and can push them. */

#ifndef PHYSICS_MODEL_BLOCKS_H
#define PHYSICS_MODEL_BLOCKS_H

#include "impacts.h"
#include "layout_checks.h"

struct s_physics_rigid_body;
struct s_physics_model_node;
struct s_physics_entry;

/* The start of a shape's tag element, which names the shape's materials. The shape's user value points here
   for the material lookup. Restoring the shape clears that pointer. */
struct s_shape_material_indices
{
	byte unknown00[4];
	short material_index; /* Index into the model materials, or NONE for no material key. */
	short surface_material_index; /* Returned even when material_index is NONE. */
};
CHECK_SIZE(s_shape_material_indices, 8);
CHECK_OFFSET(s_shape_material_indices, material_index, 4);
CHECK_OFFSET(s_shape_material_indices, surface_material_index, 6);

/* A material of the model. physics_model_get_body_material returns global_key if it names a global material.
   Otherwise it returns fallback_key without checking it. */
struct s_physics_model_material
{
	long fallback_key;
	long global_key;
	short phantom_force_index; /* For the material of a phantom, the index of its rules in phantom_forces. */
	byte unknown0a[2];
};
CHECK_SIZE(s_physics_model_material, 0xc);
CHECK_OFFSET(s_physics_model_material, phantom_force_index, 8);

/* This flag lets the phantom's object carry a biped that has no carrier when the overlap begins. */
#define k_phantom_rule_sets_biped_carrier_flag 0x01000000

/* A phantom tracks and can push overlapping objects. Each rigid body has a numeric level.
   The phantom tests the other component's highest body level against its allowed range.
   Level 0 skips this test. Flags can still exclude objects by type, units by player control
   and bipeds by depletion. Body levels also set crate collision layers and pathfinding
   obstacle priorities.
   A marker is a named place on the phantom's object. The point values act along the line from
   an overlapping body to the marker, the radial values along the shortest line to the marker's
   forward axis and the forward values along that axis. The alignment and angular values turn
   the body toward the orientation of the alignment marker, if one is named, or else the marker. */
struct s_havok_phantom_force_definition
{
	dword flags;
	char minimum_body_level;
	char maximum_body_level;
	byte unknown06[2];
	long marker_name;
	long alignment_marker_name;
	real unknown10;
	real unknown14;
	real distance_exponent;
	real target_distance;
	real point_acceleration;
	real point_speed_limit;
	real radial_acceleration;
	real radial_speed_limit;
	real forward_acceleration;
	real forward_speed_limit;
	byte unknown38[0x54 - 0x38];
	real angle_exponent;
	real alignment_strength;
	real angular_speed_limit;
	byte unknown60[8];
};
CHECK_SIZE(s_havok_phantom_force_definition, 0x68);
CHECK_OFFSET(s_havok_phantom_force_definition, minimum_body_level, 4);
CHECK_OFFSET(s_havok_phantom_force_definition, marker_name, 8);
CHECK_OFFSET(s_havok_phantom_force_definition, angle_exponent, 0x54);

/* One variant of a region. The active permutation of a region selects a list of rigid bodies. */
struct s_physics_model_permutation
{
	long unknown00;
	long body_count;
	short *body_indices;
};
CHECK_SIZE(s_physics_model_permutation, 0xc);
CHECK_OFFSET(s_physics_model_permutation, body_count, 4);
CHECK_OFFSET(s_physics_model_permutation, body_indices, 8);

/* A part of the model that comes in several variants, its permutations. */
struct s_physics_model_region
{
	byte unknown00[8];
	s_physics_model_permutation *permutations;
};
CHECK_SIZE(s_physics_model_region, 0xc);
CHECK_OFFSET(s_physics_model_region, permutations, 8);

/* The loaded physics model holds bodies, links, joints and a block for each kind of shape.
   The sleep scales adjust how little a body must move before the game stops simulating its motion.
   The strict and relaxed tests measure translation and the change in orientation scaled by the shape radius.
   Each entry links two nodes or a node and the world. A link can hold bodies together without joints. */
struct s_shape_block_table
{
	byte unknown00[8];
	real strict_sleep_scale;
	real relaxed_sleep_scale;
	byte unknown10[0x2c - 0x10];
	s_havok_phantom_force_definition *phantom_forces; /* A material selects its force definition. */
	long entry_count;
	s_physics_entry *entries;
	long body_count;
	s_physics_rigid_body *rigid_bodies;
	long material_count;
	s_physics_model_material *materials;
	s_impact_tag_block spheres;
	s_impact_tag_block sphere_sets;
	s_impact_tag_block capsules;
	s_impact_tag_block boxes;
	s_impact_tag_block triangles;
	s_impact_tag_block convex_hulls;
	s_impact_tag_block hull_vertices;
	s_impact_tag_block hull_planes;
	byte unknown88[8];
	s_impact_tag_block shape_lists;
	s_impact_tag_block list_children;
	s_impact_tag_block shape_trees;
	byte unknowna8[4];
	byte *tree_code; /* Each shape tree takes a slice aligned to 16 bytes. */
	s_impact_tag_block hinges;
	s_impact_tag_block ragdolls;
	byte unknownc0[4];
	s_physics_model_region *regions;
	long node_count;
	s_physics_model_node *physics_nodes;
	byte unknownd0[0xe8 - 0xd0];
	s_impact_tag_block limited_hinges;
	s_impact_tag_block ball_and_socket_joints;
	s_impact_tag_block springs;
	s_impact_tag_block prismatic_joints;
	s_impact_tag_block phantom_shapes;
};
CHECK_SIZE(s_shape_block_table, 0x110);
CHECK_OFFSET(s_shape_block_table, strict_sleep_scale, 8);
CHECK_OFFSET(s_shape_block_table, relaxed_sleep_scale, 0xc);
CHECK_OFFSET(s_shape_block_table, phantom_forces, 0x2c);
CHECK_OFFSET(s_shape_block_table, entry_count, 0x30);
CHECK_OFFSET(s_shape_block_table, entries, 0x34);
CHECK_OFFSET(s_shape_block_table, body_count, 0x38);
CHECK_OFFSET(s_shape_block_table, rigid_bodies, 0x3c);
CHECK_OFFSET(s_shape_block_table, materials, 0x44);
CHECK_OFFSET(s_shape_block_table, spheres, 0x48);
CHECK_OFFSET(s_shape_block_table, sphere_sets, 0x50);
CHECK_OFFSET(s_shape_block_table, capsules, 0x58);
CHECK_OFFSET(s_shape_block_table, boxes, 0x60);
CHECK_OFFSET(s_shape_block_table, triangles, 0x68);
CHECK_OFFSET(s_shape_block_table, convex_hulls, 0x70);
CHECK_OFFSET(s_shape_block_table, hull_vertices, 0x78);
CHECK_OFFSET(s_shape_block_table, hull_planes, 0x80);
CHECK_OFFSET(s_shape_block_table, shape_lists, 0x90);
CHECK_OFFSET(s_shape_block_table, list_children, 0x98);
CHECK_OFFSET(s_shape_block_table, shape_trees, 0xa0);
CHECK_OFFSET(s_shape_block_table, tree_code, 0xac);
CHECK_OFFSET(s_shape_block_table, hinges, 0xb0);
CHECK_OFFSET(s_shape_block_table, ragdolls, 0xb8);
CHECK_OFFSET(s_shape_block_table, regions, 0xc4);
CHECK_OFFSET(s_shape_block_table, node_count, 0xc8);
CHECK_OFFSET(s_shape_block_table, physics_nodes, 0xcc);
CHECK_OFFSET(s_shape_block_table, limited_hinges, 0xe8);
CHECK_OFFSET(s_shape_block_table, ball_and_socket_joints, 0xf0);
CHECK_OFFSET(s_shape_block_table, springs, 0xf8);
CHECK_OFFSET(s_shape_block_table, prismatic_joints, 0x100);
CHECK_OFFSET(s_shape_block_table, phantom_shapes, 0x108);

/* The sizes of the elements in the shape blocks above. A shape starts at the beginning of a list, tree or phantom
   element and after k_physics_model_shape_header_size bytes (physics_part_tables.h) in the others. Spheres and
   boxes also have a transform that places them, at the offset given here. */
#define k_sphere_element_size 0x80
#define k_sphere_transform_offset 0x30
#define k_sphere_set_element_size 0xb0
#define k_capsule_element_size 0x50
#define k_box_element_size 0x90
#define k_box_transform_offset 0x40
#define k_triangle_element_size 0x60
#define k_convex_hull_element_size 0x100
#define k_shape_list_element_size 0x38
#define k_shape_tree_element_size 0x14
#define k_phantom_shape_element_size 0x20

/* Returns the shape inside the indexed element, or NULL for an unknown type. Types 0 through 6
   select spheres, capsules, boxes, triangles, hulls, sphere sets and phantoms. Types 14 and 15
   select lists and trees. For a sphere or box the result is the transform that places it.
   The index must be in range. */
void *__fastcall physics_model_resolve_shape_key(short type, s_shape_block_table *table, short index);

#endif

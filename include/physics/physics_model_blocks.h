/* The physics model tag maps an object's nodes, its moving parts, to rigid bodies, links and joints.
   Start at s_physics_model_tag, the whole tag. The other records here are parts of it.
   Each body names its collision shape by a type, an e_shape_key_type, and an index in the block of that type.
   Shapes also name materials. A material can select the rules for a phantom, a volume
   that tracks overlapping objects and can push them. */

#ifndef PHYSICS_MODEL_BLOCKS_H
#define PHYSICS_MODEL_BLOCKS_H

#include "impacts.h"
#include "layout_checks.h"

struct s_physics_rigid_body;
struct s_physics_model_node;

/* The start of a shape's tag element, which names the shape's materials. The shape's user value points here
   for the material lookup. Restoring the shape clears that pointer. */
struct s_shape_material_indices
{
	byte unknown00[4];
	short material_index; /* Index into the model materials, or NONE for no material key. */
	short surface_material_index; /* Index of a global surface material. physics_model_get_body_material
	   writes it through its output pointer even when material_index is NONE. */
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

/* Flags of a phantom's rules (s_physlib_phantom_force_definition::flags). physlib_components.cpp has those that exclude
   objects, and physlib_phantom_forces.cpp the bits that change the push. */
#define k_phantom_rule_sets_biped_carrier_flag 0x01000000 /* The object carries a biped that enters without a carrier. */

/* The rules of a phantom: which of the objects that overlap it count, and how it pushes them.
   Each rigid body has a numeric level. The phantom tests the other component's highest body level against its
   allowed range. Level 0 skips this test. Flags can still exclude objects by type, units by player control
   and bipeds whose body vitality is used up. Body levels also set crate collision layers and pathfinding
   obstacle priorities.
   A marker is a named place on the phantom's object. The point values act along the line from
   an overlapping body to the marker, the radial values along the shortest line to the marker's
   forward axis and the forward values along that axis. The alignment and angular values turn
   the body toward the orientation of the alignment marker, if one is named, or else the marker.
   An exponent above 0.001 scales the acceleration by that power of the distance or angle. The forward
   values use a fixed distance of 10000 for this. The point and radial forces can brake the body near
   target_distance when the velocity step exceeds 0.001 and no flag skips the stopping test. */
struct s_physlib_phantom_force_definition
{
	dword flags; /* the k_phantom_rule_ flags */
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
CHECK_SIZE(s_physlib_phantom_force_definition, 0x68);
CHECK_OFFSET(s_physlib_phantom_force_definition, minimum_body_level, 4);
CHECK_OFFSET(s_physlib_phantom_force_definition, marker_name, 8);
CHECK_OFFSET(s_physlib_phantom_force_definition, angle_exponent, 0x54);

/* Flags of a joint in a link, s_physics_link_constraint::flags. */
#define k_physics_link_constraint_holds_body_flag 1 /* The joint can hold the link's nodes together in one body. */
#define k_physics_link_constraint_suppresses_impact_flag 2 /* The joint makes no impact (impacts.cpp). */

/* One joint of a link, named by its kind and by its index in the block of that kind. The code calls a joint a
   constraint. Joint creation reads this record as s_component_joint_override (physlib_component_constraints.h). */
struct s_physics_link_constraint
{
	short constraint_type; /* an e_physics_joint_kind (physlib_components.h) */
	short constraint_index;
	byte flags;
	byte unknown05[3];
	real strength; /* Replaces the friction of a limited hinge or ragdoll joint unless zero. */
};
CHECK_SIZE(s_physics_link_constraint, 0xc);
CHECK_OFFSET(s_physics_link_constraint, strength, 8);

/* A link between two nodes, or between a node and the world, with the joints that make it up. Without joints it
   can still hold the bodies of two nodes together. Joint creation reads this record as
   s_component_joint_override_group. */
struct s_physics_link
{
	short material_a; /* the material of each side, for the impacts of the link's joints */
	short material_b;
	short nodes[2]; /* NONE for the world */
	long constraint_count;
	s_physics_link_constraint *constraints;
	byte unknown10[8];
};
CHECK_SIZE(s_physics_link, 0x18);
CHECK_OFFSET(s_physics_link, nodes, 4);
CHECK_OFFSET(s_physics_link, constraints, 0xc);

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

/* The types that a shape key in the tag can name, each the block in which the shape lies.
   They differ from the kinds in e_physlib_shape_type. */
enum e_shape_key_type
{
	_physics_shape_sphere = 0,
	_physics_shape_capsule = 1,
	_physics_shape_box = 2,
	_physics_shape_triangle = 3,
	_physics_shape_convex_hull = 4,
	_physics_shape_sphere_set = 5,
	_physics_shape_phantom = 6,
	_physics_shape_list = 14,
	_physics_shape_tree = 15
};

/* The physics model tag itself. It holds bodies, links, joints and a block for each kind of shape.
   When a body enters the physics world, the sleep scales adjust how little it must move before the game
   stops simulating its motion.
   Two tests, strict and relaxed, compare the body with a saved pose. Each scale multiplies the limits of its test.
   By default the strict test allows less movement. Both measure translation and the change in orientation scaled
   by the shape radius. */
struct s_physics_model_tag
{
	byte unknown00[8];
	real strict_sleep_scale;
	real relaxed_sleep_scale;
	byte unknown10[0x2c - 0x10];
	s_physlib_phantom_force_definition *phantom_forces; /* A material selects its force definition. */
	long link_count;
	s_physics_link *links;
	long body_count;
	s_physics_rigid_body *rigid_bodies;
	long material_count;
	s_physics_model_material *materials;
	s_physics_model_block spheres;
	s_physics_model_block sphere_sets;
	s_physics_model_block capsules;
	s_physics_model_block boxes;
	s_physics_model_block triangles;
	s_physics_model_block hull_shapes;
	s_physics_model_block hull_vertices;
	s_physics_model_block hull_planes;
	byte unknown88[8];
	s_physics_model_block shape_lists;
	s_physics_model_block list_children;
	s_physics_model_block shape_trees;
	byte unknowna8[4];
	byte *tree_code; /* Each shape tree takes a slice aligned to 16 bytes. */
	s_physics_model_block hinges;
	s_physics_model_block ragdolls;
	byte unknownc0[4];
	s_physics_model_region *regions;
	long node_count;
	s_physics_model_node *physics_nodes;
	byte unknownd0[0xe8 - 0xd0];
	s_physics_model_block limited_hinges;
	s_physics_model_block ball_and_socket_joints;
	s_physics_model_block springs;
	s_physics_model_block prismatic_joints;
	s_physics_model_block phantom_shapes;
};
CHECK_SIZE(s_physics_model_tag, 0x110);
CHECK_OFFSET(s_physics_model_tag, strict_sleep_scale, 8);
CHECK_OFFSET(s_physics_model_tag, relaxed_sleep_scale, 0xc);
CHECK_OFFSET(s_physics_model_tag, phantom_forces, 0x2c);
CHECK_OFFSET(s_physics_model_tag, link_count, 0x30);
CHECK_OFFSET(s_physics_model_tag, links, 0x34);
CHECK_OFFSET(s_physics_model_tag, body_count, 0x38);
CHECK_OFFSET(s_physics_model_tag, rigid_bodies, 0x3c);
CHECK_OFFSET(s_physics_model_tag, materials, 0x44);
CHECK_OFFSET(s_physics_model_tag, spheres, 0x48);
CHECK_OFFSET(s_physics_model_tag, sphere_sets, 0x50);
CHECK_OFFSET(s_physics_model_tag, capsules, 0x58);
CHECK_OFFSET(s_physics_model_tag, boxes, 0x60);
CHECK_OFFSET(s_physics_model_tag, triangles, 0x68);
CHECK_OFFSET(s_physics_model_tag, hull_shapes, 0x70);
CHECK_OFFSET(s_physics_model_tag, hull_vertices, 0x78);
CHECK_OFFSET(s_physics_model_tag, hull_planes, 0x80);
CHECK_OFFSET(s_physics_model_tag, shape_lists, 0x90);
CHECK_OFFSET(s_physics_model_tag, list_children, 0x98);
CHECK_OFFSET(s_physics_model_tag, shape_trees, 0xa0);
CHECK_OFFSET(s_physics_model_tag, tree_code, 0xac);
CHECK_OFFSET(s_physics_model_tag, hinges, 0xb0);
CHECK_OFFSET(s_physics_model_tag, ragdolls, 0xb8);
CHECK_OFFSET(s_physics_model_tag, regions, 0xc4);
CHECK_OFFSET(s_physics_model_tag, node_count, 0xc8);
CHECK_OFFSET(s_physics_model_tag, physics_nodes, 0xcc);
CHECK_OFFSET(s_physics_model_tag, limited_hinges, 0xe8);
CHECK_OFFSET(s_physics_model_tag, ball_and_socket_joints, 0xf0);
CHECK_OFFSET(s_physics_model_tag, springs, 0xf8);
CHECK_OFFSET(s_physics_model_tag, prismatic_joints, 0x100);
CHECK_OFFSET(s_physics_model_tag, phantom_shapes, 0x108);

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

/* Returns the shape that a key names: the one inside the element at index in the block of its type, an
   e_shape_key_type. For a sphere or box that is the transform that places it. An unknown type gives NULL.
   The index must be in range. */
void *__fastcall physics_model_resolve_shape_key(short type, s_physics_model_tag *table, short index);

#endif

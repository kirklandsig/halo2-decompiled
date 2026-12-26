/* The physics model tag maps an object's nodes to rigid bodies, links and joints.
   Each body names its collision shape by a block type and an index within that block. */

#ifndef PHYSICS_MODEL_BLOCKS_H
#define PHYSICS_MODEL_BLOCKS_H

#include "impacts.h"
#include "layout_checks.h"

struct s_physics_rigid_body;
struct s_physics_entry;

/* A shape's user value points back to its tag element. The material lookup reads this prefix. */
struct s_shape_material_indices
{
	byte unknown00[4];
	short material_index; /* Index into the model materials, or NONE for no material key. */
	short surface_material_index; /* Returned even when material_index is NONE. */
};
CHECK_SIZE(s_shape_material_indices, 8);
CHECK_OFFSET(s_shape_material_indices, material_index, 4);
CHECK_OFFSET(s_shape_material_indices, surface_material_index, 6);

/* The loaded physics model. Insertion scales the strict and relaxed distance and angle limits
   for putting a body to sleep. Each entry links two nodes or a node and the world.
   A link can hold bodies together even with no joints. */
struct s_shape_block_table
{
	byte unknown00[8];
	real strict_sleep_scale;
	real relaxed_sleep_scale;
	byte unknown10[0x2c - 0x10];
	byte *phantom_forces; /* A material selects its force definition. */
	long entry_count;
	s_physics_entry *entries;
	long body_count;
	s_physics_rigid_body *rigid_bodies;
	s_impact_tag_block materials;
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
	byte *regions;
	long node_count;
	byte *nodes;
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
CHECK_OFFSET(s_shape_block_table, materials, 0x40);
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
CHECK_OFFSET(s_shape_block_table, nodes, 0xcc);
CHECK_OFFSET(s_shape_block_table, limited_hinges, 0xe8);
CHECK_OFFSET(s_shape_block_table, ball_and_socket_joints, 0xf0);
CHECK_OFFSET(s_shape_block_table, springs, 0xf8);
CHECK_OFFSET(s_shape_block_table, prismatic_joints, 0x100);
CHECK_OFFSET(s_shape_block_table, phantom_shapes, 0x108);

/* Returns the shape inside the indexed element, or NULL for an unknown type. Types 0 through 6
   select spheres, capsules, boxes, triangles, hulls, sphere sets and phantoms. Types 14 and 15
   select lists and trees. For a sphere or box the result is the transform that places it.
   The index must be in range. */
void *__fastcall physics_model_resolve_shape_key(short type, s_shape_block_table *table, short index);

#endif

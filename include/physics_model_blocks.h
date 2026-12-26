/* Access to the tag blocks of a physics model: the constraints (joints) of six kinds, a walk over all of
   them, and the shapes that the model's tag refers to by type and index. */

#ifndef PHYSICS_MODEL_BLOCKS_H
#define PHYSICS_MODEL_BLOCKS_H

#include "impacts.h"
#include "layout_checks.h"

struct s_physics_rigid_body;
struct s_physics_entry;

/* Each shape keeps a pointer to the tag element that supplied it. */
struct s_shape_material_indices
{
	byte unknown00[4];
	short material_index;
	short surface_material_index;
};
CHECK_SIZE(s_shape_material_indices, 8);
CHECK_OFFSET(s_shape_material_indices, material_index, 4);
CHECK_OFFSET(s_shape_material_indices, surface_material_index, 6);

struct s_shape_block_table
{
	byte unknown00[8];
	real strict_sleep_scale;
	real relaxed_sleep_scale;
	byte unknown10[0x30 - 0x10];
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
	byte *tree_code;
	byte unknownb0[0xc8 - 0xb0];
	long node_count;
	byte unknowncc[0x108 - 0xcc];
	s_impact_tag_block phantom_shapes;
};
CHECK_SIZE(s_shape_block_table, 0x110);
CHECK_OFFSET(s_shape_block_table, strict_sleep_scale, 8);
CHECK_OFFSET(s_shape_block_table, relaxed_sleep_scale, 0xc);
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
CHECK_OFFSET(s_shape_block_table, node_count, 0xc8);
CHECK_OFFSET(s_shape_block_table, phantom_shapes, 0x108);

/* Gets the shape that a type and an index name, or null for an unknown type. In the first six blocks the
   shape lies behind the tag's own values, 0x20 to 0x40 bytes into the element. index is not checked. */
void *__fastcall physics_model_resolve_shape_key(short type, s_shape_block_table *table, short index);

#endif

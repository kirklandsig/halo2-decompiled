/* Builds the physics shapes of a collision model. map_construct_physics_shapes calls it for each one. */

#ifndef COLLISION_MODEL_SHAPES_H
#define COLLISION_MODEL_SHAPES_H

#include "base_definitions.h"
#include "layout_checks.h"

#define k_collision_model_bsp_entry_size 0x44
#define k_collision_model_bsp_data_offset 4

/* The node moves this collision tree (BSP) with the object. The BSP and physics tree arrays run in parallel. */
struct s_collision_model_bsp_entry
{
	signed char node_index;
	byte unknown01[3];
	byte data[0x40];
};
CHECK_SIZE(s_collision_model_bsp_entry, k_collision_model_bsp_entry_size);
CHECK_OFFSET(s_collision_model_bsp_entry, data, k_collision_model_bsp_data_offset);

/* Each region has one or more versions, called permutations. Each has its own collision trees. */
struct s_permutation_physics_shapes
{
	long unknown00;
	long bsp_count;
	s_collision_model_bsp_entry *bsps;
	long bsp_tree_count;
	byte *bsp_trees;
};
CHECK_SIZE(s_permutation_physics_shapes, 0x14);

struct s_collision_model_region
{
	long name;
	long permutation_count;
	s_permutation_physics_shapes *permutations;
};
CHECK_SIZE(s_collision_model_region, 0xc);

struct s_collision_model_regions_view
{
	byte unknown00[0x1c];
	long region_count;
	s_collision_model_region *regions;
};
CHECK_OFFSET(s_collision_model_regions_view, regions, 0x20);

/* Visits every region and permutation. For each BSP tree with surfaces, builds the surface
   collection, tree and wrapper in the tag's own storage. */
void __fastcall collision_model_construct_shapes(long tag_index);

#endif

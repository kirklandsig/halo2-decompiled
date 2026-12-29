/* Builds the physics shapes of a collision model. map_construct_physics_shapes calls it for each one. */

#ifndef COLLISION_MODEL_SHAPES_H
#define COLLISION_MODEL_SHAPES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "structure_geometry.h"

struct s_bsp_shape_storage;

/* A collision tree (BSP) of the model and the node that moves it with the object. A BSP divides space with planes,
   and its leaves lead to the surfaces to collide with. */
struct s_collision_model_bsp_entry
{
	signed char node_index;
	byte unknown01[3];
	s_bsp3d bsp;
};
CHECK_SIZE(s_collision_model_bsp_entry, 0x44);
CHECK_OFFSET(s_collision_model_bsp_entry, bsp, 0x4);

/* One version of a region of the model, called a permutation, with the collision trees of its own. Entry i of
   bsp_trees has the room and the search code for the physics shapes of entry i of bsps. */
struct s_permutation_physics_shapes
{
	long unknown00;
	long bsp_count;
	s_collision_model_bsp_entry *bsps;
	long bsp_tree_count;
	s_bsp_shape_storage *bsp_trees; /* level_collision_shape.h */
};
CHECK_SIZE(s_permutation_physics_shapes, 0x14);

/* A part of the model. The object can select one permutation for the region or leave it unselected. */
struct s_collision_model_region
{
	long name;
	long permutation_count;
	s_permutation_physics_shapes *permutations;
};
CHECK_SIZE(s_collision_model_region, 0xc);

/* The start of a collision model tag, up to its regions. */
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

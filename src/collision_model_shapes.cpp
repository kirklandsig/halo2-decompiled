// @flags /O2 /Gr
/* Builds the physics shapes of a collision model. map_construct_physics_shapes calls it for each one. */

#include "base_definitions.h"
#include "globals.h"
#include "collision_model_shapes.h"
#include "level_collision_shape.h"

#define k_bsp_shape_storage_size 0x70
#define k_collision_model_bsp_entry_size 0x44
#define k_collision_model_bsp_data_offset 4

/* The two arrays run in parallel. Each entry in bsps starts with the node index and three padding
   bytes. The corresponding entry in bsp_trees holds the surface collection, tree and wrapper. */
struct s_permutation_physics_shapes
{
	byte field_0[8];
	byte *bsps;
	long bsp_tree_count;
	byte *bsp_trees;
};

struct s_collision_model_region
{
	long field_0;
	long permutation_count;
	s_permutation_physics_shapes *permutations;
};

struct s_collision_model_regions_view
{
	byte field_0[0x1c];
	long region_count;
	s_collision_model_region *regions;
};

// Builds the shapes of every BSP in every region and permutation of a collision model.
// @retail 0x2122b0
void collision_model_construct_shapes(long tag_index)
{
	s_collision_model_regions_view *model = (s_collision_model_regions_view *)g_tag_instances[tag_index & 0xffff].bytes;
	for (long region_index = 0; region_index < model->region_count; region_index++)
	{
		s_collision_model_region *region = &model->regions[region_index];
		for (long permutation_index = 0; permutation_index < region->permutation_count; permutation_index++)
		{
			s_permutation_physics_shapes *permutation = &region->permutations[permutation_index];
			for (long bsp_index = 0; bsp_index < permutation->bsp_tree_count; bsp_index++)
			{
				byte *bsp_entries = permutation->bsps;

				collision_bsp_construct_shapes(
					(long)(permutation->bsp_trees + bsp_index * k_bsp_shape_storage_size),
					bsp_entries + bsp_index * k_collision_model_bsp_entry_size + k_collision_model_bsp_data_offset);
			}
		}
	}
}

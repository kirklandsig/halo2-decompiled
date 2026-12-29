// @flags /O2 /Gr
/* Builds the physics shapes of a collision model. map_construct_physics_shapes calls it for each one.
   Each region of the model can have several versions (permutations) with their own collision trees (BSPs). */

#include "base_definitions.h"
#include "globals.h"
#include "tag_links.h"
#include "collision_model_shapes.h"
#include "level_collision_shape.h"

// Builds shapes for each BSP tree with surfaces in every region and permutation of a collision model.
// @retail 0x2122b0
void collision_model_construct_shapes(long tag_index)
{
	// Each tag supplies raw bytes. The collision model view locates the region table.
	s_collision_model_regions_view *model =
		(s_collision_model_regions_view *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	for (long region_index = 0; region_index < model->region_count; region_index++)
	{
		s_collision_model_region *region = &model->regions[region_index];
		for (long permutation_index = 0; permutation_index < region->permutation_count; permutation_index++)
		{
			s_permutation_physics_shapes *permutation = &region->permutations[permutation_index];
			for (long bsp_index = 0; bsp_index < permutation->bsp_tree_count; bsp_index++)
			{
				// This reads permutation->bsps[bsp_index].bsp. The address is computed in bytes from the
				// start of the list to match the original's code.
				byte *bsp_entries = (byte *)permutation->bsps;

				// bsps holds the collision trees. bsp_trees holds storage for their physics shapes in the same order.
				// The builder takes the address of that storage as a long.
				collision_bsp_construct_shapes(
					(long)&permutation->bsp_trees[bsp_index],
					bsp_entries + bsp_index * (long)sizeof(s_collision_model_bsp_entry) +
						(long)offsetof(s_collision_model_bsp_entry, bsp));
			}
		}
	}
}

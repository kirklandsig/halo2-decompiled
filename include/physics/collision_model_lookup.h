/* Finding the collision model in an object's current pose and visiting the parts its region choices select. */

#ifndef COLLISION_MODEL_LOOKUP_H
#define COLLISION_MODEL_LOOKUP_H

#include "base_definitions.h"
#include "object_drawing_state.h"

/* A collision tree (BSP) divides space with planes. The low byte of its key selects the node transform. */
#define k_bsp_key_node_mask 0xff

struct s_bsp3d;
struct s_model_tag_view;
struct s_collision_model_regions_view;

/* The object supplies a transform for each node and chooses a version of each model region.
   This version is called a permutation. It selects the collision BSPs to visit for that region. */
struct s_collision_model_lookup
{
	long object_index;
	s_model_tag_view *model_tag_data;
	s_collision_model_regions_view *found_collision_tag;
	signed char *region_permutations; /* one for each region of the model */
	transform4x3f *matrices_by_node; /* one for each node of the model */

	/* Returns true if it finds both models and fills in the object's region choices and node transforms.
	   If either model is missing, it returns false and leaves the lookup untouched. */
	bool initialize(long object_handle);
};

/* Walks the BSPs selected by the object's region choices. collision_model_bsp_iterator_initialize
   prepares the walk. Each successful advance() selects the next BSP.
   Unlike s_collision_model_lookup, this record uses the collision model's region and permutation
   indices in region_permutations.
   The walk skips regions with a missing or out-of-range permutation or no BSPs in that permutation.
   The key packs node, BSP, permutation and region from low byte to high. NONE also marks the start. */
struct s_collision_model_walk
{
	s_collision_model_regions_view *collision_tag;
	signed char region_permutations[k_model_region_limit];
	union
	{
		dword bsp_key;
		struct
		{
			byte node_index;
			byte bsp_index;
			byte permutation_index;
			byte region_index;
		};
	};
	s_bsp3d *current_bsp;

	/* Returns true if it selects another BSP and sets current_bsp and bsp_key to identify it.
	   At the end it clears current_bsp, sets bsp_key to NONE and returns false. */
	bool advance();
};

struct s_collision_walk_start;
struct s_model_collision_mappings;

/* Returns a pointer to the collision BSP selected by the region, permutation and BSP bytes of the key.
   Ignores the node byte. */
s_bsp3d *__fastcall collision_model_object_resolve_bsp_key(s_collision_model_lookup *lookup, dword bsp_key);

/* Prepares the iterator to visit the BSPs selected by the object's region permutations.
   The first advance() selects the first BSP.
   The initializer maps model permutations to collision regions and skips unmapped regions.
   NULL permutations select the first permutation in every region. Without model data,
   the initializer copies the supplied choices directly.
   The s_collision_walk_start view in physlib_bsp_surface_keys.cpp stores the address and key as longs.
   Its s_collision_permutation_choices field lets the initializer copy all region choices at once. */
void __fastcall collision_model_bsp_iterator_initialize(
	dword collision_tag, s_collision_walk_start *iterator, s_model_collision_mappings *model_tag_data,
	signed char *region_permutations);

#endif

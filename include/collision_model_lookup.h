/* Finding the collision model in an object's current pose and visiting the parts its region choices select. */

#ifndef COLLISION_MODEL_LOOKUP_H
#define COLLISION_MODEL_LOOKUP_H

#include "base_definitions.h"
#include "object_drawing_state.h"

/* The low byte of a collision BSP key selects the node transform. */
#define k_bsp_key_node_mask 0xff

struct s_model_tag_view;
struct s_collision_model_regions_view;

/* The object supplies a permutation for each region and a transform for each node. */
struct s_collision_model_lookup
{
	long object_index;
	s_model_tag_view *model_tag_data;
	s_collision_model_regions_view *collision_model_definition;
	void *region_permutations;
	void *matrices_by_node;

	/* Leaves the lookup untouched and returns false if the object lacks a model or collision model. */
	bool initialize(long object_handle);
};

/* The walk skips regions with a missing or out-of-range permutation or no BSPs in that permutation.
   The key packs node, BSP, permutation and region from low byte to high. NONE also marks the start. */
struct s_collision_model_walk
{
	s_collision_model_regions_view *collision_model;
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
	void *current_bsp;

	/* Selects the next BSP. At the end clears current_bsp, sets bsp_key to NONE and returns false. */
	bool advance();
};

struct s_collision_walk_start;
struct s_model_collision_mappings;

/* The region, permutation and BSP bytes select the BSP. The node byte is ignored. */
void *__fastcall collision_model_object_resolve_bsp_key(s_collision_model_lookup *lookup, dword bsp_key);

/* Prepares the iterator to visit the BSPs selected by the object's region permutations.
   The first advance() selects the first BSP.
   The initializer maps model permutations to collision regions and skips unmapped regions.
   NULL permutations select the first permutation in every region. Without model data,
   the initializer copies the supplied choices directly.
   The s_mix_output view in havok_bsp_surface_keys.cpp stores the address and key as longs
   and lets the initializer copy the region permutations as a single record. */
void __fastcall collision_model_bsp_iterator_initialize(
	dword collision_model, s_collision_walk_start *iterator, s_model_collision_mappings *model_tag_data,
	signed char *region_permutations);

#endif

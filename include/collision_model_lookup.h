#ifndef COLLISION_MODEL_LOOKUP_H
#define COLLISION_MODEL_LOOKUP_H

#include "base_definitions.h"

struct s_tag_ref_data;

/* The object supplies a permutation for each region and a transform for each node. */
struct s_collision_model_lookup
{
	long object_index;
	s_tag_ref_data *model_tag_data;
	s_tag_ref_data *collision_model_definition;
	void *region_permutations;
	void *matrices_by_node;

	bool initialize(long object_index);
};

struct s_table;
/* The node in the key of a bsp (s_collision_model_walk::bsp_key) */
#define k_bsp_key_node_mask 0xff

/* A negative permutation skips the region and the key packs node, BSP, permutation and region from low byte to high. */
struct s_collision_model_walk
{
	s_table *collision_model;
	signed char region_permutations[16];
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

	bool advance();
};

struct s_table_holder;
struct s_mix_output;
struct s_mix_source;

/* Returns the collision BSP at a position of s_collision_model_walk. The lowest byte, the node, is not needed for
   that. */
void *__fastcall collision_model_object_resolve_bsp_key(s_table_holder *holder, dword position);

/* Maps the selected permutations of up to 16 model regions to collision regions for s_collision_model_walk. */
void __fastcall collision_model_bsp_iterator_initialize(
	dword collision_model, s_mix_output *iterator, s_mix_source *model_tag_data, signed char *region_permutations);

#endif

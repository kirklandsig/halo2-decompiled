/* A model's nodes carry its pose. Each region shows one permutation, which can change with damage or a change of
   state. */

#ifndef RENDER_MODEL_NODES_AND_PERMUTATIONS_H
#define RENDER_MODEL_NODES_AND_PERMUTATIONS_H

#include "base_definitions.h"

struct s_render_model_tag_view;
struct transform4x3f;
struct rigid_transform_scaled;
union vector3f;
union point3f;
struct s_region_permutation_choice;

/* Applies parent_matrix to descendants only. Each sibling list stops at the first index outside either the
   model's node array or the supplied node_count. */
void __stdcall render_model_build_child_node_matrices(
	s_render_model_tag_view const *definition, transform4x3f const *parent_matrix, long node_index,
	long node_count, transform4x3f *node_matrices);

/* Gives the default pose of a render model, one orientation for each node. */
void __fastcall render_model_get_default_orientations(
	s_render_model_tag_view const *definition, rigid_transform_scaled *orientations);

/* Finds a node of a model by name, or NONE. The result is also the index of the node's matrix in an
   object. */
long __fastcall model_find_node_by_name(long model_index, long name);

/* Returns the render model referenced by the model tag. */
void *__fastcall model_get_render_model(long model_index);

/* Uses the given position and axes as the parent transform for the root's local pose. The queue ensures
   that each parent has its matrix before its children need it. */
void __fastcall render_model_build_node_matrices(
	vector3f const *forward, vector3f const *up, point3f const *position,
	s_render_model_tag_view const *definition, transform4x3f *node_matrices,
	rigid_transform_scaled const *orientations);

/* Clears both arrays, then picks a weighted variant choice for each unfixed region. Without one, picks among
   permutations that allow random selection, falling back to the first. Fixed regions stay at NONE. */
void __fastcall render_model_choose_permutations(
	long model_index, long variant_index, char *permutation_indices,
	s_region_permutation_choice *region_choices, dword fixed_region_mask);

/* Returns whether a variant choice matched. A filter of NONE selects all regions. A damage state of NONE keeps
   the current damage and only force allows a decrease. Unless bit_index is NONE, each region's bit in bit_mask
   supplies that state flag. A change of damage can replace the region's effect. */
bool __fastcall object_change_region_permutations(
	long object_index, long model_index, long variant_index, long region_filter, long damage_state,
	bool force, long bit_index, short bit_mask, char *permutation_indices,
	s_region_permutation_choice *region_choices);

#endif

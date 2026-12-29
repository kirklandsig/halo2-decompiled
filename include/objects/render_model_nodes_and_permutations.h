/* A model's nodes carry its pose. Each region, a part such as the head, shows one permutation, a look that can
   change with damage or a change of state. */

#ifndef RENDER_MODEL_NODES_AND_PERMUTATIONS_H
#define RENDER_MODEL_NODES_AND_PERMUTATIONS_H

#include "base_definitions.h"

struct s_render_model_tag_view;
struct transform4x3f;
struct rigid_transform_scaled;
union vector3f;
union point3f;
struct s_region_permutation_choice;

/* Applies the same change of pose, delta, to every descendant's existing matrix. Leaves node_index
   itself alone. Each sibling list stops at the first index outside the model's node array or node_count. */
void __stdcall render_model_build_child_node_matrices(
	s_render_model_tag_view const *definition, transform4x3f const *delta, long node_index,
	long node_count, transform4x3f *node_matrices);

/* Gives each node its default rotation and position and a scale of 1. Together these form the
   model's default pose. */
void __fastcall render_model_get_default_orientations(
	s_render_model_tag_view const *definition, rigid_transform_scaled *orientations);

/* Finds a node of a model by name, or NONE. The result is also the index of the node's matrix in an
   object. */
long __fastcall model_find_node_by_name(long model_index, long name);

/* Returns the referenced s_render_model_tag_view. Both the model and its render model must exist. */
void *__fastcall model_get_render_model(long model_index);

/* Builds each node's matrix from its local pose in orientations and its parent's matrix. The given position
   and axes stand in for the parent of the root. */
void __fastcall render_model_build_node_matrices(
	vector3f const *forward, vector3f const *up, point3f const *position,
	s_render_model_tag_view const *definition, transform4x3f *node_matrices,
	rigid_transform_scaled const *orientations);

/* Clears both arrays and chooses a permutation for each region outside hidden_region_mask. Regions in the
   mask stay at NONE, which hides them. A model variant lists the choices it allows for a region. Each entry
   has a weight and can offer alternative looks. The function picks among the entries by weight. Without a
   variant choice, it picks among permutations that allow random selection, falling back to the first.
   permutation_indices holds the visible permutations. region_choices saves the variant entries and state
   for later changes. */
void __fastcall render_model_choose_permutations(
	long model_index, long variant_index, char *permutation_indices,
	s_region_permutation_choice *region_choices, dword hidden_region_mask);

/* Changes the selected regions' looks and returns true if any region finds a match in the variant.
   Each region searches its saved variant entry. If that entry is NONE, it searches all entries for
   the region. The search tries the requested damage state and flags first, then the same damage state
   without flags.
   A region without a match keeps its look. A filter of NONE selects all regions. A damage state of NONE
   keeps the current damage and only force allows a decrease. Unless bit_index is NONE, each region's bit
   in bit_mask supplies that state flag. A change of damage can replace the region's effect. */
bool __fastcall object_change_region_permutations(
	long object_index, long model_index, long variant_index, long region_filter, long damage_state,
	bool force, long bit_index, short bit_mask, char *permutation_indices,
	s_region_permutation_choice *region_choices);

#endif

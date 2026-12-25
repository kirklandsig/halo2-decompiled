/* What the game asks of a model: its nodes by name, their default pose and their matrices, and which
   permutation, one of several looks, each region of an object shows. */

#ifndef RENDER_MODEL_NODES_AND_PERMUTATIONS_H
#define RENDER_MODEL_NODES_AND_PERMUTATIONS_H

#include "base_definitions.h"

struct s_render_model_definition;
struct transform4x3f;
struct rigid_transform_scaled;
union vector3f;
union point3f;
struct s_region_permutation_choice;

/* Applies parent_matrix to descendants only. Each sibling list stops at the first index outside either the
   model's node array or the supplied node_count. */
void __stdcall render_model_build_child_node_matrices(
	s_render_model_definition const *definition, transform4x3f const *parent_matrix, long node_index,
	long node_count, transform4x3f *field_50);

/* Gives the default pose of a render model, one orientation for each node. */
void __fastcall render_model_get_default_orientations(
	s_render_model_definition const *definition, rigid_transform_scaled *orientations);

/* Finds a node of a model by name, or NONE. The result is also the index of the node's matrix in an
   object. */
long __fastcall render_model_find_named_entry(long render_model_index, long name);

/* Returns the definition of the render model that a model names. Despite its name, the parameter is the
   model. */
void *__fastcall render_model_get_model_definition(long render_model_index);

/* Uses the given position and axes as the parent transform for the root's local pose. The queue ensures
   that each parent has its matrix before its children need it. */
void __fastcall render_model_build_node_matrices(
	vector3f const *forward, vector3f const *up, point3f const *position,
	s_render_model_definition const *definition, transform4x3f *field_50,
	rigid_transform_scaled const *orientations);

/* Picks the permutations of a new object by chance, from its variant or, where that has nothing for a
   region, from all permutations of the region. */
void __fastcall render_model_choose_permutations(
	long render_model_index, long variant_index, char *permutation_indices,
	s_region_permutation_choice *region_choices, dword fixed_region_mask);

/* Returns true if a variant choice matches in the selected region or any region for region_filter of NONE. */
bool __fastcall object_change_region_permutations(
	long object_index, long render_model_index, long variant_index, long region_filter, long name,
	bool force, long bit_index, short bit_mask, char *permutation_indices,
	s_region_permutation_choice *region_choices);

#endif

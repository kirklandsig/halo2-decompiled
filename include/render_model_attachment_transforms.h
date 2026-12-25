/* Finds groups of markers by name and places visible markers on the nodes of a render model. */

#ifndef RENDER_MODEL_ATTACHMENT_TRANSFORMS_H
#define RENDER_MODEL_ATTACHMENT_TRANSFORMS_H

#include "base_definitions.h"

struct transform4x3f;
struct s_object_marker;
struct s_first_person_marker;

/* Gets the index of the render model's marker group with the name, or NONE. */
long __fastcall render_model_marker_group_index(long render_model_index, long marker_name);

/* Fills up to count markers with the shown markers of the group, placed on the node matrices in field_50,
   and returns how many it filled. */
long __fastcall render_model_get_group_markers(
	long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *field_50, bool mirrored, s_object_marker *markers,
	long count);

short __fastcall render_model_get_named_markers(
	long render_model_index, long marker_name, byte const *region_permutations, long model_index,
	long const *node_remapping, long node_count, transform4x3f const *field_50, bool mirrored,
	s_first_person_marker *markers, long count);

/* Moves the node and its descendants toward the target for its node-relative marker. */
void __fastcall render_model_reach_marker_target(
	long render_model_index, long node_index, transform4x3f *nodes, transform4x3f const *marker_matrix,
	transform4x3f const *target_matrix, real weight, long node_count);

#endif

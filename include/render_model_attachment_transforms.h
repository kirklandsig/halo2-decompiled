/* Markers locate attachments on a model. A two-bone chain can bring a marker toward a target, such as a hand grip
   on a weapon. */

#ifndef RENDER_MODEL_ATTACHMENT_TRANSFORMS_H
#define RENDER_MODEL_ATTACHMENT_TRANSFORMS_H

#include "base_definitions.h"

struct transform4x3f;
struct s_object_marker;
struct s_first_person_marker;

/* Returns the first matching group index, or NONE for a missing model, empty name or no match. */
long __fastcall render_model_marker_group_index(long render_model_index, long marker_name);

/* Places up to count visible markers and returns the number written, zero for group NONE. A null permutation
   table shows all markers. Optional node_remapping selects the node matrices. Mirroring reverses the left
   axis. */
long __fastcall render_model_get_group_markers(
	long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *node_matrices, bool mirrored, s_object_marker *markers,
	long count);

/* Looks up the group by name and returns the number of markers placed as above. Ignores model_index and
   node_count. */
short __fastcall render_model_get_named_markers(
	long render_model_index, long marker_name, byte const *region_permutations, long model_index,
	long const *node_remapping, long node_count, transform4x3f const *node_matrices, bool mirrored,
	s_first_person_marker *markers, long count);

/* Moves the chain and its descendants to bring the node-relative marker toward the target. Requires a parent and
   grandparent. Weight blends position from current (0) to target (1). Rotation uses the full target. */
void __fastcall render_model_reach_marker_target(
	long render_model_index, long node_index, transform4x3f *nodes, transform4x3f const *marker_matrix,
	transform4x3f const *target_matrix, real weight, long node_count);

#endif

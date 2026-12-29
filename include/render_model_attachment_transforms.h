/* Finds groups of markers on a render model by name and places the visible ones on its nodes. A marker is a
   named place on the model that locates an attachment. A two-bone chain can bring a marker toward a target,
   such as a hand grip on a weapon. */

#ifndef RENDER_MODEL_ATTACHMENT_TRANSFORMS_H
#define RENDER_MODEL_ATTACHMENT_TRANSFORMS_H

#include "base_definitions.h"

struct transform4x3f;
struct s_object_marker;
struct s_first_person_marker;

/* Returns the first matching group index, or NONE for a missing model, empty name or no match. */
long __fastcall render_model_marker_group_index(long render_model_index, long marker_name);

/* Places up to count visible markers in the space of node_matrices. Returns the number written,
   zero for group NONE. Each region shows one version of itself, called a permutation.
   A marker appears if it belongs to that permutation or has no region. A null permutation table
   shows all markers. Optional node_remapping maps model nodes to matrix indices.
   Mirroring reverses the placed marker's left axis. */
long __fastcall render_model_get_group_markers(
	long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *node_matrices, bool mirrored, s_object_marker *markers,
	long count);

/* Looks up the group by name and returns the number of markers placed as above.
   Neither model_node_count nor node_matrix_capacity limits the lookup. */
short __fastcall render_model_get_named_markers(
	long render_model_index, long marker_name, byte const *region_permutations, long model_node_count,
	long const *node_remapping, long node_matrix_capacity, transform4x3f const *node_matrices, bool mirrored,
	s_first_person_marker *markers, long count);

/* Bends the parent and grandparent to bring the node's marker toward the target.
   marker_matrix places the marker relative to its node. target_matrix gives the desired marker pose
   in the same space as nodes. The function removes the marker offset to find the node's target pose.
   Weight blends the node's position from current (0) to target (1). The marker gets the full target
   rotation. Reach stops at 98% of the combined bone length. The node's descendants follow its change.
   Does nothing if either ancestor is missing. The solver leaves the three nodes unchanged if either
   bone or the distance from the grandparent to the blended node target is at most 0.01 units.
   The function still computes the change in the node's pose and applies it to its descendants. */
void __fastcall render_model_reach_marker_target(
	long render_model_index, long node_index, transform4x3f *nodes, transform4x3f const *marker_matrix,
	transform4x3f const *target_matrix, real weight, long node_count);

#endif

// @flags /O2 /arch:SSE /Gr
/* Finds groups of markers by name and places visible markers on the nodes of a render model. A marker is a
   named place on the model, such as a hand grip on a weapon. Start at render_model_get_named_markers.
   render_model_reach_marker_target, at the end, bends a chain of three nodes to bring a marker toward a
   target, as for a hand on a weapon. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_markers.h"
#include <math.h>
#include "render_model_attachment_transforms.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "two_bone_chain.h"
#include "render_model_nodes_and_permutations.h"
#include "render_model_tag.h"
#include "string_handles.h"

#define k_real_epsilon 0.0001f

// Returns the model definition stored in the tag data.
PRIVATE inline s_render_model_tag_view *render_model_view_get(long render_model_index)
{
	return (s_render_model_tag_view *)g_tag_instances[render_model_index & k_tag_index_mask].bytes;
}

// Gets the index of the render model's marker group with the given name, or NONE.
// Empty and missing names never select a group.
// @retail 0x1d8f00
long render_model_marker_group_index(long render_model_index, long marker_name)
{
	long result = NONE;

	if (render_model_index != NONE && marker_name != NONE && marker_name != _string_id_none)
	{
		s_render_model_tag_view *definition = render_model_view_get(render_model_index);
		long i;

		for (i = 0; i < definition->marker_group_count; i++)
		{
			if (definition->marker_groups[i].name == marker_name)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

/* Tells whether the marker belongs to the visible version (permutation) of its region. A marker in no region always counts as
   shown, and so does every marker when there is no table of region permutations. */
PRIVATE __forceinline bool marker_permutation_visible(byte const *region_permutations, s_render_model_marker const *marker)
{
	bool result = true;

	if (region_permutations && marker->region_index != NONE)
	{
		result = region_permutations[marker->region_index] == (byte)marker->permutation_index;
	}
	return result;
}

// Builds the marker's transform relative to its node, with a scale of 1. The caller copies the marker's own
// scale to s_object_marker::scale.
PRIVATE __forceinline void render_model_build_marker_transform(transform4x3f *marker_matrix, point3f const *translation, quaternionf const *rotation)
{
	matrix3x3_from_quaternion(&marker_matrix->rotation, rotation);
	marker_matrix->position.x = 0.0f;
	marker_matrix->position.y = 0.0f;
	marker_matrix->position.z = 0.0f;
	marker_matrix->scale = 1.0f;
	marker_matrix->position = *translation;
}

/* The cursor tracks the current marker by index and by byte offset within the group.
   The address at marker_offset is also &marker_group->markers[marker_index].
   The separate byte cursor preserves the original loop over marker addresses. */
struct s_render_model_marker_cursor
{
	long marker_offset;
	s_render_model_marker_group *marker_group;
	long marker_index;
};

/* Negates the value in place. Kept as a function with this optimization off to match the original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline void real_negate_in_place(real *value)
{
	*value = 0.0f - *value;
}
#pragma optimize("g", on)

// Writes the group's visible markers, at most count, in the space of the supplied node matrices and returns
// how many there are. First-person callers transform them from view space to world space afterward.
// The optional map translates model nodes to matrix indices.
PRIVATE __forceinline long render_model_place_visible_markers(long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *node_matrices, bool mirrored, s_object_marker *markers, long count)
{
	// Taking the address keeps the output parameter on the stack.
	s_object_marker **markers_reference = &markers;
	s_object_marker *next_marker;
	long placed_count = 0;
	s_render_model_marker_cursor cursor;

	if (marker_group_index != NONE)
	{
		cursor.marker_group = &render_model_view_get(render_model_index)->marker_groups[marker_group_index];

		cursor.marker_index = 0;
		if (cursor.marker_group->marker_count > 0)
		{
			next_marker = *markers_reference;
			cursor.marker_offset = 0;
			while (true)
			{
				s_render_model_marker *marker =
					(s_render_model_marker *)((byte *)cursor.marker_group->markers + cursor.marker_offset);

				if (marker_permutation_visible(region_permutations, marker))
				{
					s_object_marker *out;
					long node_index;

					if (placed_count >= count)
					{
						break;
					}
					node_index = marker->node_index;
					out = next_marker;
					placed_count++;
					next_marker++;
					if (node_remapping)
					{
						node_index = node_remapping[node_index];
					}
					out->node_index = (short)node_index;
					render_model_build_marker_transform(&out->node_matrix, &marker->translation, &marker->rotation);
					matrix4x3_concatenate(&node_matrices[out->node_index], &out->node_matrix, &out->matrix);
					out->scale = marker->scale;

					// Mirroring reverses the left axis after placement.
					if (mirrored)
					{
						out->matrix.left.i = 0.0f - out->matrix.left.i;
						real_negate_in_place(&out->matrix.left.j);
						real_negate_in_place(&out->matrix.left.k);
					}
				}
				cursor.marker_index++;
				cursor.marker_offset += sizeof(s_render_model_marker);
				if (cursor.marker_index >= cursor.marker_group->marker_count)
					break;
			}
		}
	}
	return placed_count;
}

// Places the group's visible markers on the supplied node matrices and returns the number written, up to count.
// @retail 0x1d8f50
long render_model_get_group_markers(long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *node_matrices, bool mirrored, s_object_marker *markers, long count)
{
	return render_model_place_visible_markers(marker_group_index, render_model_index, region_permutations,
		node_remapping, node_matrices, mirrored, markers, count);
}

/* Finds the group by name, places its visible markers and returns the number written, up to count.
   Placement follows render_model_get_group_markers. Neither the model's node count nor the capacity
   of the matrix array limits the lookup.
   The parameters are read through pointers to match the original's code. */
// @retail 0x1d90b0
short render_model_get_named_markers(long render_model_index, long marker_name, byte const *region_permutations, long model_node_count,
	long const *node_remapping, long node_matrix_capacity, transform4x3f const *node_matrices, bool mirrored, s_first_person_marker *markers,
	long count)
{
	byte const *const *region_permutations_reference = &region_permutations;
	long const *const *node_remapping_reference = &node_remapping;
	transform4x3f const *const *node_matrices_reference = &node_matrices;
	bool const *mirrored_reference = &mirrored;
	s_first_person_marker *const *markers_reference = &markers;
	long const *count_reference = &count;
	long const *model_node_count_reference = &model_node_count;
	long const *node_matrix_capacity_reference = &node_matrix_capacity;
	long marker_group_index = render_model_marker_group_index(render_model_index, marker_name);
	// s_first_person_marker adds no fields to s_object_marker (first_person_users.cpp).
	return render_model_get_group_markers(marker_group_index, render_model_index, *region_permutations_reference,
		*node_remapping_reference, *node_matrices_reference, *mirrored_reference,
		(s_object_marker *)*markers_reference, *count_reference);
}

/* Bends the grandparent and parent to bring the node's marker toward the target.
   Removes the marker's local transform to find the target pose for the node. Weight blends only the
   node's position. The marker gets the full target rotation. The node's descendants inherit its change.
   The solver, two_bone_chain_reach_target, limits reach to 98% of the two bones' combined length.
   It changes nothing if either bone or the distance from the grandparent to the blended node target
   is at most 0.01 units. */
// @retail 0x1d90e0
void render_model_reach_marker_target(long render_model_index, long node_index, transform4x3f *nodes, transform4x3f const *marker_matrix,
	transform4x3f const *target_matrix, real weight, long node_count)
{
	s_render_model_tag_view *definition = render_model_view_get(render_model_index);
	short parent_node_index = definition->nodes[node_index].parent_node_index;

	if (parent_node_index != NONE)
	{
		short grandparent_node_index = definition->nodes[parent_node_index].parent_node_index;

		if (grandparent_node_index != NONE)
		{
			transform4x3f target;
			transform4x3f node_inverse;
			transform4x3f delta;

			// Remove the marker offset to get the target pose of the node itself.
			matrix4x3_invert(marker_matrix, &target);
			matrix4x3_concatenate(target_matrix, &target, &target);
			matrix4x3_invert(&nodes[node_index], &node_inverse);
			if (!(fabs(weight - 1.0f) < k_real_epsilon))
			{
				target.position.x = nodes[node_index].position.x * (1.0f - weight) + target.position.x * weight;
				target.position.y = nodes[node_index].position.y * (1.0f - weight) + target.position.y * weight;
				target.position.z = nodes[node_index].position.z * (1.0f - weight) + target.position.z * weight;
			}
			two_bone_chain_reach_target(&target, &nodes[node_index], &nodes[grandparent_node_index], &nodes[parent_node_index]);

			// Descendants inherit the change from the old pose.
			matrix4x3_concatenate(&nodes[node_index], &node_inverse, &delta);
			render_model_build_child_node_matrices(definition, &delta, node_index, node_count,
				nodes);
		}
	}
}

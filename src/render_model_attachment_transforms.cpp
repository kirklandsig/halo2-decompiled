// @flags /O2 /arch:SSE /Gr
/* The markers of a render model: finds a marker group by its name, places the markers of a group on the
   matrices of a model's nodes, and bends a chain of three nodes so that a marker on the last one reaches a
   target, as for a hand on a weapon. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_markers.h"
#include <math.h>

#define k_real_epsilon 0.0001f

/* one marker of a group (0x24 bytes), placed relative to its node; a region_index of NONE is no region */
struct s_render_model_marker
{
	char region_index;
	char permutation_index;
	byte node_index;
	byte unknown03;
	point3f translation;
	quaternionf rotation;
	real scale;
};

/* a named group of markers (0xc bytes) */
struct s_render_model_marker_group
{
	long name;
	long marker_count;
	s_render_model_marker *markers;
};

/* a node of the model (0x60 bytes) */
struct s_render_model_node_view
{
	long name;
	short parent_node_index;
	byte unknown06[0x60 - 6];
};

struct s_render_model_view
{
	byte unknown00[0x48];
	long node_count;
	s_render_model_node_view *nodes;
	byte unknown50[0x58 - 0x50];
	long marker_group_count;
	s_render_model_marker_group *marker_groups;
};

struct s_first_person_marker;

matrix3x3 *matrix3x3_from_quaternion(matrix3x3 *out, quaternionf const *q);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
void matrix4x3_from_position_and_quaternion(transform4x3f *out, point3f const *position, quaternionf const *rotation);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
void two_bone_chain_reach_target(transform4x3f *target, transform4x3f *end, transform4x3f *root, transform4x3f *mid);
struct s_render_model_definition;
void __stdcall render_model_build_child_node_matrices(s_render_model_definition const *definition, transform4x3f const *parent_matrix,
	long node_index, long node_count, transform4x3f *field_50);

PRIVATE inline s_render_model_view *render_model_view_get(long render_model_index)
{
	return (s_render_model_view *)g_tag_instances[render_model_index & 0xffff].bytes;
}

/* Gets the index of the render model's marker group with the name, or NONE. */
// @retail 0x1d8f00
long render_model_marker_group_index(long render_model_index, long marker_name)
{
	long result = NONE;

	if (render_model_index != NONE && marker_name != NONE && marker_name != 0)
	{
		s_render_model_view *definition = render_model_view_get(render_model_index);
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

/* Tells whether the marker's region shows the marker's permutation. A marker in no region always counts as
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

/* Makes a marker's matrix relative to its node, with a scale of 1. */
PRIVATE __forceinline void render_model_build_marker_transform(transform4x3f *marker_matrix, point3f const *translation, quaternionf const *rotation)
{
    matrix3x3_from_quaternion((matrix3x3 *)&marker_matrix->forward, rotation);
    marker_matrix->position.x = 0.0f;
    marker_matrix->position.y = 0.0f;
    marker_matrix->position.z = 0.0f;
    marker_matrix->scale = 1.0f;
    marker_matrix->position = *translation;
}

/* the place in a marker group while it is walked through; marker_offset is in bytes */
struct s_render_model_marker_cursor
{
	long marker_offset;
	s_render_model_marker_group *marker_group;
	long marker_index;
};

/* Kept as a function with this optimization off to match the original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline void real_negate_in_place(real *value)
{
	*value = 0.0f - *value;
}
#pragma optimize("g", on)

/* Fills up to count markers with the shown markers of the group, each placed on its node's matrix, and
   returns how many it filled. node_remapping, when given, turns a node of the model into an index of the
   matrices; mirrored turns the left axis of each marker around. */
PRIVATE __forceinline long render_model_place_visible_markers(long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *field_50, bool mirrored, s_object_marker *markers, long count)
{
	s_object_marker **markers_reference = &markers;
	s_object_marker *next_marker;
	long result = 0;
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
				s_render_model_marker *marker = (s_render_model_marker *)((byte *)cursor.marker_group->markers + cursor.marker_offset);

				if (marker_permutation_visible(region_permutations, marker))
				{
					s_object_marker *out;
					long node_index;

					if (result >= count)
					{
						break;
					}
					node_index = marker->node_index;
					out = next_marker;
					result++;
					next_marker++;
					if (node_remapping)
					{
						node_index = node_remapping[node_index];
					}
					out->node_index = (short)node_index;
					render_model_build_marker_transform(&out->node_matrix, &marker->translation, &marker->rotation);
					matrix4x3_concatenate(&field_50[out->node_index], &out->node_matrix, &out->matrix);
					out->scale = marker->scale;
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
	return result;
}

// Fills up to count markers with the shown markers of the group, placed on the node matrices in field_50, and
// returns how many it filled.
// @retail 0x1d8f50
long render_model_get_group_markers(long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *field_50, bool mirrored, s_object_marker *markers, long count)
{
	return render_model_place_visible_markers(marker_group_index, render_model_index, region_permutations,
		node_remapping, field_50, mirrored, markers, count);
}

/* Does the same as render_model_get_group_markers for the group with the name. model_index and node_count are
   not used. The parameters are read through pointers to match the original's code. */
// @retail 0x1d90b0
short render_model_get_named_markers(long render_model_index, long marker_name, byte const *region_permutations, long model_index,
	long const *node_remapping, long node_count, transform4x3f const *field_50, bool mirrored, s_first_person_marker *markers,
	long count)
{
	byte const *const *region_permutations_reference = &region_permutations;
	long const *const *node_remapping_reference = &node_remapping;
	transform4x3f const *const *node_matrices_reference = &field_50;
	bool const *mirrored_reference = &mirrored;
	s_first_person_marker *const *markers_reference = &markers;
	long const *count_reference = &count;
	long const *model_index_reference = &model_index;
	long const *node_count_reference = &node_count;
	long marker_group_index = render_model_marker_group_index(render_model_index, marker_name);
	return render_model_get_group_markers(marker_group_index, render_model_index, *region_permutations_reference,
		*node_remapping_reference, *node_matrices_reference, *mirrored_reference, (s_object_marker *)*markers_reference, *count_reference);
}

/* Bends the chain of the node, its parent and its grandparent so that the marker on the node reaches the
   target, then moves the nodes below it along. marker_matrix is relative to the node. A weight below 1 leaves
   the node nearer to its own position, but it still takes the whole turn. Does nothing for a node without a
   parent and a grandparent. */
// @retail 0x1d90e0
void render_model_reach_marker_target(long render_model_index, long node_index, transform4x3f *nodes, transform4x3f const *marker_matrix,
	transform4x3f const *target_matrix, real weight, long node_count)
{
	s_render_model_view *definition = render_model_view_get(render_model_index);
	short parent_node_index = definition->nodes[node_index].parent_node_index;

	if (parent_node_index != NONE)
	{
		short grandparent_node_index = definition->nodes[parent_node_index].parent_node_index;

		if (grandparent_node_index != NONE)
		{
			transform4x3f target;
			transform4x3f node_inverse;
			transform4x3f delta;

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
			matrix4x3_concatenate(&nodes[node_index], &node_inverse, &delta);
			render_model_build_child_node_matrices((s_render_model_definition const *)definition, &delta, node_index, node_count,
				nodes);
		}
	}
}

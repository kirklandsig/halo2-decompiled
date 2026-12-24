// @flags /O2 /arch:SSE /Gr
/* RENDER_MODEL_ATTACHMENT_TRANSFORMS.CPP: a render model's named marker groups, the markers
   of a group placed on an object's node matrices, and pulling a node chain
   toward a marker */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_markers.h"
#include <math.h>

#define k_real_epsilon 0.0001f

/* one marker of a group (0x24 bytes) */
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

/* a node (0x60 bytes) */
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

/* the index of the render model's marker group with the name, or NONE */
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

/* whether the marker's region shows the marker's permutation (always without
   a region permutation table, or for markers in no region) */
PRIVATE __forceinline bool marker_permutation_visible(byte const *region_permutations, s_render_model_marker const *marker)
{
	bool result = true;

	if (region_permutations && marker->region_index != NONE)
	{
		result = region_permutations[marker->region_index] == (byte)marker->permutation_index;
	}
	return result;
}

/* fills up to count markers of the group, each placed on its node's matrix;
   returns how many it filled */
PRIVATE __forceinline void render_model_build_marker_transform(transform4x3f *arg_0, point3f const *arg_1, quaternionf const *arg_2)
{
    matrix3x3_from_quaternion((matrix3x3 *)&arg_0->forward, arg_2);
    arg_0->position.x = 0.0f;
    arg_0->position.y = 0.0f;
    arg_0->position.z = 0.0f;
    arg_0->scale = 1.0f;
    arg_0->position = *arg_1;
}

struct s_render_model_marker_cursor
{
	long marker_offset;
	s_render_model_marker_group *marker_group;
	long marker_index;
};

#pragma optimize("g", off)
PRIVATE __forceinline void real_negate_in_place(real *arg_0)
{
	*arg_0 = 0.0f - *arg_0;
}
#pragma optimize("g", on)

PRIVATE __forceinline long render_model_place_visible_markers(long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *field_50, bool mirrored, s_object_marker *markers, long count)
{
	s_object_marker **local_1 = &markers;
	s_object_marker *local_2;
	long result = 0;
	s_render_model_marker_cursor local_3;

	if (marker_group_index != NONE)
	{
		local_3.marker_group = &render_model_view_get(render_model_index)->marker_groups[marker_group_index];

		local_3.marker_index = 0;
		if (local_3.marker_group->marker_count > 0)
		{
			local_2 = *local_1;
			local_3.marker_offset = 0;
			while (true)
			{
				s_render_model_marker *marker = (s_render_model_marker *)((byte *)local_3.marker_group->markers + local_3.marker_offset);

				if (marker_permutation_visible(region_permutations, marker))
				{
					s_object_marker *out;
					long node_index;

					if (result >= count)
					{
						break;
					}
					node_index = marker->node_index;
					out = local_2;
					result++;
					local_2++;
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
				local_3.marker_index++;
				local_3.marker_offset += sizeof(s_render_model_marker);
				if (local_3.marker_index >= local_3.marker_group->marker_count)
					break;
			}
		}
	}
	return result;
}

// Fills the output array with visible markers from the indexed group and returns the number written.
// @retail 0x1d8f50
long render_model_get_group_markers(long marker_group_index, long render_model_index, byte const *region_permutations,
	long const *node_remapping, transform4x3f const *field_50, bool mirrored, s_object_marker *markers, long count)
{
	return render_model_place_visible_markers(marker_group_index, render_model_index, region_permutations,
		node_remapping, field_50, mirrored, markers, count);
}

/* render_model_get_group_markers for the group with the name */
// @retail 0x1d90b0
short render_model_get_named_markers(long render_model_index, long marker_name, byte const *region_permutations, long model_index,
	long const *node_remapping, long node_count, transform4x3f const *field_50, bool mirrored, s_first_person_marker *markers,
	long count)
{
	byte const *const *local_0 = &region_permutations;
	long const *const *local_1 = &node_remapping;
	transform4x3f const *const *local_2 = &field_50;
	bool const *local_3 = &mirrored;
	s_first_person_marker *const *local_4 = &markers;
	long const *local_5 = &count;
	long const *local_6 = &model_index;
	long const *local_7 = &node_count;
	long local_8 = render_model_marker_group_index(render_model_index, marker_name);
	return render_model_get_group_markers(local_8, render_model_index, *local_0,
		*local_1, *local_2, *local_3, (s_object_marker *)*local_4, *local_5);
}

/* moves the node and its parent and grandparent so the marker on the node
   reaches the target (weighted toward the node's own position), then carries
   the node's children along */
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

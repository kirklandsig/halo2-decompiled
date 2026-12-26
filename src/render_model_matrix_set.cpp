// @flags /O2 /arch:SSE /Gr
/* Puts together all the matrices a render model is drawn with: those of its nodes, the blends of several
   nodes, and for each region the selection that its section uses. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "geometry_cache.h"
#include <string.h>
#include "render_model_matrix_set.h"
#include "geometry_cache_memory.h"
#include "render_model_matrices.h"
#include "object_transforms.h"
#include "render_model_tag.h"
#include "render_geometry.h"
#include "structure_geometry.h"

enum
{
	k_node_matrix_limit = 255,
	k_default_section_node_count = 40,  /* of a section that does not say how many nodes it uses */
};

/* The base matrices are those of the nodes and then the blended ones. A model whose sections have node lists of their
   own keeps only the first, and the sections copy theirs from the full set. Other sections use the base matrices.
   This helper stays separate from render_model_build_matrix_set to match the original's code. */
PRIVATE __forceinline void node_matrices_build(long model_index, transform4x3f const *nodes, byte const *region_sections, s_render_model_matrix_set *matrix_set,
	s_render_model_tag_view *model, long blend_group_index)
{
	__declspec(align(16)) s_node_matrix scratch_matrices[k_node_matrix_limit];
	s_node_matrix *matrices = (model->flags & k_render_model_has_region_nodes_flag) ? scratch_matrices : matrix_set->transforms;
	matrix_set->region_count = (short)model->region_count;
	long matrix_count = render_model_build_vertex_matrices(model_index, matrices, nodes);
	// The blended matrices of the detail level
	s_model_blend_list *blend_group = TABLE_ENTRY(s_model_blend_list, model->blend_groups, blend_group_index);
	for (long blend_index = 0; blend_index < blend_group->blend_count; blend_index++)
	{
		s_render_model_node_blend *blend = &blend_group->blends[blend_index];
		s_node_matrix blended_matrix;
		memset(&blended_matrix, 0, sizeof(blended_matrix));
		real weight_total = 0.0f;
		for (dword influence_index = 0; influence_index < k_blend_node_count; influence_index++)
		{
			dword node_index = blend->nodes[influence_index];
			if (node_index == k_no_blend_node)
				break;
			s_node_matrix *node_matrix = &matrices[node_index];
			real weight = influence_index < k_blend_node_count - 1 ? blend->weights[influence_index] : 1.0f - weight_total;
			blended_matrix.rows[0][0] = node_matrix->rows[0][0] * weight + blended_matrix.rows[0][0];
			blended_matrix.rows[0][1] = node_matrix->rows[0][1] * weight + blended_matrix.rows[0][1];
			blended_matrix.rows[0][2] = node_matrix->rows[0][2] * weight + blended_matrix.rows[0][2];
			blended_matrix.rows[0][3] = node_matrix->rows[0][3] * weight + blended_matrix.rows[0][3];
			blended_matrix.rows[1][0] = node_matrix->rows[1][0] * weight + blended_matrix.rows[1][0];
			blended_matrix.rows[1][1] = node_matrix->rows[1][1] * weight + blended_matrix.rows[1][1];
			blended_matrix.rows[1][2] = node_matrix->rows[1][2] * weight + blended_matrix.rows[1][2];
			blended_matrix.rows[1][3] = node_matrix->rows[1][3] * weight + blended_matrix.rows[1][3];
			blended_matrix.rows[2][0] = node_matrix->rows[2][0] * weight + blended_matrix.rows[2][0];
			blended_matrix.rows[2][1] = node_matrix->rows[2][1] * weight + blended_matrix.rows[2][1];
			blended_matrix.rows[2][2] = node_matrix->rows[2][2] * weight + blended_matrix.rows[2][2];
			blended_matrix.rows[2][3] = node_matrix->rows[2][3] * weight + blended_matrix.rows[2][3];
			weight_total = weight + weight_total;
		}
		matrices[matrix_count++] = blended_matrix;
	}
	if (model->flags & k_render_model_has_region_nodes_flag)
	{
		matrix_set->transforms[0] = matrices[0];
		matrix_count = 1;
	}
	matrix_set->base_matrix_count = (short)matrix_count;
	// The range of each region: copies of the matrices that its section lists, or the base matrices
	for (long region_index = 0; region_index < model->region_count; region_index++)
	{
		byte section_index = region_sections[region_index];
		if (section_index != k_no_render_model_section)
		{
			s_model_section_record *section = TABLE_ENTRY(s_model_section_record, model->sections, section_index);
			s_render_model_section_geometry *geometry = NULL;
			if (!g_geometry_cache_memory || geometry_cache_block_acquire(&section->block, 0))
				geometry = (s_render_model_section_geometry *)section->geometry;
			if (geometry->node_count > 0)
			{
				byte *nodes_of_section = geometry->nodes;
				matrix_set->region_matrix_ranges[region_index][0] = (short)matrix_count;
				matrix_set->region_matrix_ranges[region_index][1] = *(short *)&geometry->node_count;
				for (long map_index = 0; map_index < geometry->node_count; map_index++)
					matrix_set->transforms[matrix_count++] = matrices[nodes_of_section[map_index]];
			}
			else
			{
				matrix_set->region_matrix_ranges[region_index][0] = 0;
				matrix_set->region_matrix_ranges[region_index][1] = section->info.node_count;
				if (!matrix_set->region_matrix_ranges[region_index][1])
					matrix_set->region_matrix_ranges[region_index][1] = (short)(model->node_count < k_default_section_node_count ? model->node_count : k_default_section_node_count);
			}
		}
		else
		{
			matrix_set->region_matrix_ranges[region_index][0] = 0;
			matrix_set->region_matrix_ranges[region_index][1] = 0;
		}
	}
}

// Builds the matrices of the nodes, blended nodes and shown sections of a model from the places of its nodes.
// For an object, object_nodes_complete_for_rendering first fills in nodes that were left out, unless told to
// skip that. region_sections holds the section drawn for each region, or k_no_render_model_section.
// @retail 0x137800
void render_model_build_matrix_set(long object_index, long model_index, transform4x3f const *nodes, byte const *region_sections, long detail_level, bool skip_node_completion, s_render_model_matrix_set *matrix_set)
{
	s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
	long blend_group_index = model->level_blend_groups[detail_level];
	if (!skip_node_completion && object_index != NONE)
		nodes = object_nodes_complete_for_rendering(object_index, region_sections, nodes);
	node_matrices_build(model_index, nodes, region_sections, matrix_set, model, blend_group_index);
}

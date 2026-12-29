// @flags /O2 /arch:SSE /Gr
// Builds the matrices that place a model's vertices, one for each node of its skeleton and one for each blend,
// a weighted mix of up to four nodes. Then gives each visible region, a part of the model such as the head,
// a range of them. The region draws a section, the piece of geometry for its look and detail level. A section can
// have a node map, a list of the nodes that it uses. Its vertices index that list, so the region then gets copies
// of the matrices in the order of the list. Start at render_model_build_matrix_set, at the end.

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
#include "port_differences.h"

enum
{
	k_scratch_matrix_limit = 255,  /* room in scratch space for the nodes and blends of one model, unchecked */
	/* the two numbers in an entry of region_matrix_ranges */
	_region_first_matrix = 0,
	_region_matrix_count = 1,
	k_default_section_node_limit = 40,  /* cap on the model's node count when the section gives no count */
};

/* Builds the node and blend matrices and records which range of them each region uses. A model with
   k_render_model_has_region_nodes_flag keeps only the first matrix and the copies for its sections. Its full
   set is built in scratch space, and the sections copy from there.
   A node that the PC version leaves out as the level loads (level_limits.h) has no matrix. Blends use the first
   matrix for a missing node. Section maps can also select blend matrices. They fall back to the first matrix
   only for indices beyond the combined list of nodes and blends.
   This helper stays separate from render_model_build_matrix_set to match the original's code. */
PRIVATE __forceinline void node_matrices_build(long render_model_index, transform4x3f const *nodes, byte const *region_sections,
	s_render_model_matrix_set *matrix_set, s_render_model_tag_view *render_model, long blend_group_index)
{
	__declspec(align(16)) s_node_matrix scratch_matrices[k_scratch_matrix_limit];
	s_node_matrix *matrices = (render_model->flags & k_render_model_has_region_nodes_flag) ? scratch_matrices : matrix_set->transforms;
	matrix_set->region_count = (short)render_model->region_count;
	long matrix_count = render_model_build_vertex_matrices(render_model_index, matrices, nodes);

	// Append blends for this detail level. The fourth node gets the weight left by the first three.
	s_model_blend_list *blend_group = TABLE_ENTRY(s_model_blend_list, render_model->blend_groups, blend_group_index);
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
			PORT_SET_IF(node_index >= (dword)render_model->node_count, node_index, 0);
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
	PORT_ONLY(long const full_set_count = matrix_count;)

	// Sections with their own lists can still copy from the full set in scratch space.
	if (render_model->flags & k_render_model_has_region_nodes_flag)
	{
		matrix_set->transforms[0] = matrices[0];
		matrix_count = 1;
	}
	matrix_set->base_matrix_count = (short)matrix_count;

	// Record where each region starts and how many matrices its section uses.
	for (long region_index = 0; region_index < render_model->region_count; region_index++)
	{
		byte section_index = region_sections[region_index];
		if (section_index != k_no_render_model_section)
		{
			s_model_section_record *section = TABLE_ENTRY(s_model_section_record, render_model->sections, section_index);
			// A visible section must already be in memory. This lookup starts no read.
			s_render_model_section_geometry *geometry = NULL;
			if (!g_geometry_cache_memory || geometry_cache_block_acquire(&section->block, k_geometry_block_resident_only))
				// section->geometry is declared as draw geometry. In a render model the node map follows it in the same
				// record.
				geometry = (s_render_model_section_geometry *)section->geometry;
			// render_model_count_matrices reserved section->info.own_node_count copies for this map.
			PORT_SET_WITH_NOTE_IF(geometry->node_count > section->info.own_node_count, geometry->node_count,
				section->info.own_node_count,
				"this level has a model with a piece that names more bones than it asks room for: the rest of them are left out");
			if (geometry->node_count > 0)
			{
				byte *node_map = geometry->nodes;
				matrix_set->region_matrix_ranges[region_index][_region_first_matrix] = (short)matrix_count;
				// The range takes just the low word of the tag count.
				matrix_set->region_matrix_ranges[region_index][_region_matrix_count] = (short)geometry->node_count;
				for (long map_index = 0; map_index < geometry->node_count; map_index++)
					matrix_set->transforms[matrix_count++] =
						matrices[PORT_VALUE_IF(node_map[map_index] >= full_set_count, 0) node_map[map_index]];
			}
			else
			{
				matrix_set->region_matrix_ranges[region_index][_region_first_matrix] = 0;
				matrix_set->region_matrix_ranges[region_index][_region_matrix_count] = section->info.node_count;
				if (!matrix_set->region_matrix_ranges[region_index][_region_matrix_count])
					matrix_set->region_matrix_ranges[region_index][_region_matrix_count] =
						(short)(render_model->node_count < k_default_section_node_limit ?
							render_model->node_count : k_default_section_node_limit);
			}
		}
		else
		{
			matrix_set->region_matrix_ranges[region_index][_region_first_matrix] = 0;
			matrix_set->region_matrix_ranges[region_index][_region_matrix_count] = 0;
		}
	}
}

// Builds the model's node and blend matrices and records the range of matrices each selected section uses.
// Unless skip_node_completion is set or object_index is NONE, first checks whether the selected sections
// need nodes that the last pose left out. Completing them can update the supplied node matrices in place.
// The overlays of a unit, movement such as that of the lips in speech, go into a shared copy of the matrices.
// The next unit with overlays overwrites that copy.
// @retail 0x137800
void render_model_build_matrix_set(long object_index, long render_model_index, transform4x3f const *nodes, byte const *region_sections,
	long detail_level, bool skip_node_completion, s_render_model_matrix_set *matrix_set)
{
	s_render_model_tag_view *render_model =
		(s_render_model_tag_view *)g_tag_instances[render_model_index & k_tag_index_mask].bytes;
	long blend_group_index = render_model->level_blend_groups[detail_level];
	if (!skip_node_completion && object_index != NONE)
		nodes = object_nodes_complete_for_rendering(object_index, region_sections, nodes);
	node_matrices_build(render_model_index, nodes, region_sections, matrix_set, render_model, blend_group_index);
}

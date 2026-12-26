// @flags /O2 /arch:SSE /Gr
// Count the matrices to reserve for render_model_build_matrix_set and build the vertex shader
// matrices for the model's nodes. The matrix set builder adds blends and section lists.

#include "render_model_tag.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <xmmintrin.h>
#include "render_model_matrices.h"
#include "render_model_matrix_set.h"
#include "structure_geometry.h"
#include "matrix_products.h"

enum
{
	k_processor_cache_line_size = 0x20
};

// Counts the matrices needed for the model's nodes, blends at this detail level and visible sections.
// Models with per-region nodes keep only the first base matrix and the sections' own lists.
// @retail 0x137650
long render_model_count_matrices(long model_index, long detail_level, byte const *region_sections)
{
	s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
	long count;

	if (model->flags & k_render_model_has_region_nodes_flag)
	{
		count = 1;
	}
	else
	{
		count = model->blend_groups[model->level_blend_groups[detail_level]].blend_count + model->node_count;
	}

	for (long region_index = 0; region_index < model->region_count; region_index++)
	{
		byte section_index = region_sections[region_index];
		if (section_index != k_no_render_model_section)
		{
			count += model->sections[section_index].info.own_node_count;
		}
	}

	return count;
}

// Builds a vertex shader matrix for each node that takes vertices from the default pose to the current pose.
// Folds scale into the three axes and puts translation in the last column. Returns the number of nodes.
// @retail 0x1376c0
long render_model_build_vertex_matrices(long model_index, s_node_matrix *matrices, transform4x3f const *nodes)
{
	s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;

	for (long node_index = 0; node_index < model->node_count; node_index++)
	{
		s_render_model_node *definition = &model->nodes[node_index];
		s_node_matrix *out = &matrices[node_index];

		// Prefetch the next node's current and inverse default transforms at offsets 0 and 32.
		_mm_prefetch((char const *)&nodes[node_index + 1], _MM_HINT_T0);
		_mm_prefetch((char const *)&nodes[node_index + 1] + k_processor_cache_line_size, _MM_HINT_T0);
		_mm_prefetch((char const *)&definition[1].inverse, _MM_HINT_T0);
		_mm_prefetch((char const *)&definition[1].inverse + k_processor_cache_line_size, _MM_HINT_T0);

		transform4x3f matrix;
		matrix4x3_concatenate(&nodes[node_index], &definition->inverse, &matrix);

		out->rows[0][0] = matrix.forward.i * matrix.scale;
		out->rows[0][1] = matrix.left.i * matrix.scale;
		out->rows[0][2] = matrix.up.i * matrix.scale;
		out->rows[1][0] = matrix.forward.j * matrix.scale;
		out->rows[1][1] = matrix.left.j * matrix.scale;
		out->rows[1][2] = matrix.up.j * matrix.scale;
		out->rows[2][0] = matrix.forward.k * matrix.scale;
		out->rows[2][1] = matrix.left.k * matrix.scale;
		out->rows[2][2] = matrix.up.k * matrix.scale;
		out->rows[0][3] = matrix.position.x;
		out->rows[1][3] = matrix.position.y;
		out->rows[2][3] = matrix.position.z;
	}

	return model->node_count;
}

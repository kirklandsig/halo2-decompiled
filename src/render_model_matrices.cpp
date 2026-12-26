// @flags /O2 /arch:SSE /Gr
/* The node matrices a render model is drawn with: how many it needs, and how they are made from the places of
   its nodes. render_model_build_matrix_set (render_model_matrix_set.cpp) puts the whole set together. */

#include "render_model_tag.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <xmmintrin.h>
#include "render_model_matrices.h"
#include "render_model_matrix_set.h"
#include "structure_geometry.h"
#include "matrix_products.h"

// Counts the matrices that a model needs: one for each node and for each blend of the detail level, or a single one if
// its sections have node lists of their own, and then those that the sections shown list. region_sections gives the
// section for each region, or k_no_render_model_section.
// @retail 0x137650
long render_model_count_matrices(long model_index, long detail_level, byte const *region_sections)
{
	s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;
	long count;

	if (model->flags & k_render_model_has_region_nodes_flag)
	{
		count = 1;
	}
	else
	{
		count = model->blend_groups[model->level_blend_groups[detail_level]].blend_count + model->node_count;
	}

	for (long i = 0; i < model->region_count; i++)
	{
		byte section_index = region_sections[i];
		if (section_index != k_no_render_model_section)
		{
			count += model->sections[section_index].info.own_node_count;
		}
	}

	return count;
}

// Builds the matrix of each node, relative to its default pose and with its scale multiplied in, in the form
// that vertex shaders read. Returns the number of nodes.
// @retail 0x1376c0
long render_model_build_vertex_matrices(long model_index, s_node_matrix *matrices, transform4x3f const *nodes)
{
	s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[model_index & 0xffff].bytes;

	for (long node_index = 0; node_index < model->node_count; node_index++)
	{
		s_render_model_node *definition = &model->nodes[node_index];
		s_node_matrix *out = &matrices[node_index];
		// The next node and its definition, two cache lines each
		_mm_prefetch((char const *)&nodes[node_index + 1], _MM_HINT_T0);
		_mm_prefetch((char const *)&nodes[node_index + 1] + 0x20, _MM_HINT_T0);
		_mm_prefetch((char const *)&definition[1].inverse, _MM_HINT_T0);
		_mm_prefetch((char const *)&definition[1].inverse + 0x20, _MM_HINT_T0);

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

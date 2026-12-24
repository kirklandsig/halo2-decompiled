// @flags /O2 /arch:SSE /Gr
/* Puts together all the matrices a render model is drawn with: those of its nodes, the blends of several
   nodes, and for each region the selection that its section uses. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "geometry_cache.h"
#include <string.h>

extern dword g_geometry_cache_memory;

/* a node's matrix as the vertex shaders read it: three rows of four, with the position in the last column */
struct s_node_matrix
{
	real rows[3][4];
};

struct s_render_model_matrix_view
{
	byte field_0[4];
	byte flags;
	byte field_5[0x17];
	long region_count;
	byte field_20[8];
	byte *sections;
	byte field_2c[0xc];
	byte *blend_groups;
	char lod_indices[0xc];
	long node_count;
};

/* the finished set: first the base matrices, then those of the regions. region_matrix_ranges holds for each
   region the first matrix and the number of matrices; field_2 is the number of regions. */
struct s_render_model_matrix_set
{
	short base_matrix_count;
	short field_2;
	short region_matrix_ranges[16][2];
	s_node_matrix transforms[256];
};

long render_model_build_vertex_matrices(long model_index, s_node_matrix *matrices, transform4x3f const *nodes);
transform4x3f const *__stdcall object_nodes_complete_for_rendering(long object_index, byte const *region_sections, transform4x3f const *nodes);

/* Fills the matrix set. The base matrices are those of the nodes and of the blended nodes, each a mix of up
   to four nodes, or only the first node's for a model with flag 4. A section that lists its own nodes gets
   copies of their matrices; any other uses the base matrices, at most 40 when it does not say how many. Kept
   apart from render_model_build_matrix_set to match the original's code. */
PRIVATE __forceinline void node_matrices_build(long model_index, transform4x3f const *nodes, byte const *region_sections, s_render_model_matrix_set *matrix_set,
	s_render_model_matrix_view *model, long blend_group_index)
{
	__declspec(align(16)) s_node_matrix scratch_matrices[255];
	s_node_matrix *matrices = (model->flags & 4) ? scratch_matrices : matrix_set->transforms;
	matrix_set->field_2 = (short)model->region_count;
	long matrix_count = render_model_build_vertex_matrices(model_index, matrices, nodes);
	byte *blend_group = model->blend_groups + blend_group_index * 12;
	for (long blend_index = 0; blend_index < *(long *)(blend_group + 4); blend_index++)
	{
		byte *blend = *(byte **)(blend_group + 8) + blend_index * 16;
		s_node_matrix blended_matrix;
		memset(&blended_matrix, 0, sizeof(blended_matrix));
		real weight_total = 0.0f;
		for (dword influence_index = 0; influence_index < 4; influence_index++)
		{
			dword node_index = blend[influence_index];
			if (node_index == 0xff)
				break;
			s_node_matrix *node_matrix = &matrices[node_index];
			real weight = influence_index < 3 ? ((real *)(blend + 4))[influence_index] : 1.0f - weight_total;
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
	if (model->flags & 4)
	{
		matrix_set->transforms[0] = matrices[0];
		matrix_count = 1;
	}
	matrix_set->base_matrix_count = (short)matrix_count;
	for (long region_index = 0; region_index < model->region_count; region_index++)
	{
		byte section_index = region_sections[region_index];
		if (section_index != 0xff)
		{
			byte *section = model->sections + section_index * 0x5c;
			byte *section_geometry = NULL;
			if (!g_geometry_cache_memory || geometry_cache_block_acquire((s_geometry_block_info *)(section + 0x38), 0))
				section_geometry = *(byte **)(section + 0x34);
			if (*(long *)(section_geometry + 0x64) > 0)
			{
				byte *node_map = *(byte **)(section_geometry + 0x68);
				matrix_set->region_matrix_ranges[region_index][0] = (short)matrix_count;
				matrix_set->region_matrix_ranges[region_index][1] = *(short *)(section_geometry + 0x64);
				for (long map_index = 0; map_index < *(long *)(section_geometry + 0x64); map_index++)
					matrix_set->transforms[matrix_count++] = matrices[node_map[map_index]];
			}
			else
			{
				matrix_set->region_matrix_ranges[region_index][0] = 0;
				matrix_set->region_matrix_ranges[region_index][1] = section[0x24];
				if (!matrix_set->region_matrix_ranges[region_index][1])
					matrix_set->region_matrix_ranges[region_index][1] = (short)(model->node_count < 40 ? model->node_count : 40);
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
// skip that. region_sections holds the section drawn for each region, 0xff for none.
// @retail 0x137800
void render_model_build_matrix_set(long object_index, long model_index, transform4x3f const *nodes, byte const *region_sections, long detail_level, bool skip_node_completion, s_render_model_matrix_set *matrix_set)
{
	s_render_model_matrix_view *model = (s_render_model_matrix_view *)g_tag_instances[model_index & 0xffff].bytes;
	long blend_group_index = model->lod_indices[detail_level];
	if (!skip_node_completion && object_index != NONE)
		nodes = object_nodes_complete_for_rendering(object_index, region_sections, nodes);
	node_matrices_build(model_index, nodes, region_sections, matrix_set, model, blend_group_index);
}

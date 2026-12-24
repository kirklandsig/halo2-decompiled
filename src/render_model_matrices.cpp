// @flags /O2 /arch:SSE /Gr
/* The node matrices a render model is drawn with: how many it needs, and how they are made from the places of
   its nodes. render_model_build_matrix_set (render_model_matrix_set.cpp) puts the whole set together. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <xmmintrin.h>

/* a node of a render model (0x60 bytes); inverse is the inverse of its matrix in the default pose */
struct s_render_model_node
{
	byte unknown00[0x28];
	transform4x3f inverse;
	byte unknown5c[4];
};

/* a section, the geometry that one permutation of a region shows (0x5c bytes); node_count is how many
   matrices of its own it needs */
struct s_render_model_permutation
{
	byte unknown00[0x25];
	byte node_count;
	byte unknown26[0x36];
};

/* what a detail level uses (12 bytes); node_count is its number of blended matrices */
struct s_render_model_lod
{
	byte unknown00[4];
	long node_count;
	byte unknown08[4];
};

struct s_render_model_view
{
	byte unknown00[4];
	byte flags;
	byte unknown05[0x17];
	long region_count;
	byte unknown20[8];
	s_render_model_permutation *permutations;
	byte unknown2c[0xc];
	s_render_model_lod *lods;
	char lod_indices[0xc];
	long node_count;
	s_render_model_node *nodes;
};

/* a node's matrix as the vertex shaders read it: three rows of four, with the position in the last column */
struct s_node_matrix
{
	real rows[3][4];
};

int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

// Counts the matrices needed to draw a render model at a detail level: one for a model with flag 4, otherwise
// one for each node and blended node, and those of the sections. permutations holds the section drawn for
// each region, 0xff for none.
// @retail 0x137650
long render_model_count_matrices(long model_index, long lod, byte const *permutations)
{
	s_render_model_view *model = (s_render_model_view *)g_tag_instances[model_index & 0xffff].bytes;
	long count;

	if (model->flags & 4)
	{
		count = 1;
	}
	else
	{
		count = model->lods[model->lod_indices[lod]].node_count + model->node_count;
	}

	for (long i = 0; i < model->region_count; i++)
	{
		byte permutation = permutations[i];
		if (permutation != 0xff)
		{
			count += model->permutations[permutation].node_count;
		}
	}

	return count;
}

// Builds the matrix of each node, relative to its default pose and with its scale multiplied in, in the form
// that vertex shaders read. Returns the number of nodes.
// @retail 0x1376c0
long render_model_build_vertex_matrices(long model_index, s_node_matrix *matrices, transform4x3f const *nodes)
{
	s_render_model_view *model = (s_render_model_view *)g_tag_instances[model_index & 0xffff].bytes;

	for (long node_index = 0; node_index < model->node_count; node_index++)
	{
		s_render_model_node *definition = &model->nodes[node_index];
		s_node_matrix *out = &matrices[node_index];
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

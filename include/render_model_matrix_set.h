/* Puts together all the matrices a render model is drawn with: those of its nodes, the blends of several
   nodes, and for each region the selection that its section uses. */

#ifndef RENDER_MODEL_MATRIX_SET_H
#define RENDER_MODEL_MATRIX_SET_H

#include "base_definitions.h"
#include "layout_checks.h"

struct transform4x3f;

/* Vertex shaders read three rows of four numbers per node, with the position in the last column. */
struct s_node_matrix
{
	real rows[3][4];
};

/* The base matrices precede the copies for individual regions. Each entry in region_matrix_ranges
   gives the first matrix index and the count for one region. */
struct s_render_model_matrix_set
{
	short base_matrix_count;
	short region_count;
	short region_matrix_ranges[16][2];
	s_node_matrix transforms[256];
};
CHECK_OFFSET(s_render_model_matrix_set, transforms, 0x44);
/* The bytes that a set with this many matrices takes */
#define RENDER_MODEL_MATRIX_SET_SIZE(matrix_count) ((matrix_count) * 48 + 0x44)

/* Builds the matrices of the nodes, blended nodes and shown sections of a model from the places of its
   nodes. */
void __fastcall render_model_build_matrix_set(
	long object_index, long model_index, transform4x3f const *nodes, byte const *region_sections,
	long detail_level, bool skip_node_completion, s_render_model_matrix_set *matrix_set);

#endif

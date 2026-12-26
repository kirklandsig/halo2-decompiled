/* The renderer builds a set of vertex matrices for each model it draws. Each visible region uses the base
   matrices or a copy in its section's node order. */

#ifndef RENDER_MODEL_MATRIX_SET_H
#define RENDER_MODEL_MATRIX_SET_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "object_drawing_state.h"

enum
{
	k_node_matrix_rows = 3,
	k_node_matrix_columns = 4,
	k_region_matrix_range_size = 2,
	k_node_matrix_capacity = 256,
};

struct transform4x3f;

/* Vertex shaders read three rows of four numbers per node, with the position in the last column. */
struct s_node_matrix
{
	real rows[k_node_matrix_rows][k_node_matrix_columns];
};
CHECK_SIZE(s_node_matrix, 0x30);

/* The base matrices precede the copies for individual regions. Each entry in region_matrix_ranges
   gives the first matrix index and the count for one region. */
struct s_render_model_matrix_set
{
	short base_matrix_count;
	short region_count;
	short region_matrix_ranges[k_model_region_limit][k_region_matrix_range_size];
	s_node_matrix transforms[k_node_matrix_capacity];
};
CHECK_OFFSET(s_render_model_matrix_set, transforms, 0x44);

/* A frame reserves only the header and the matrices in use. */
#define RENDER_MODEL_MATRIX_SET_SIZE(matrix_count) \
	((matrix_count) * (long)sizeof(s_node_matrix) + (long)offsetof(s_render_model_matrix_set, transforms))

/* Builds node and blend matrices for this detail level, then copies each visible section's node list. Sections
   must be resident. Completes deferred nodes unless skip_node_completion is set or object_index is NONE. */
void __fastcall render_model_build_matrix_set(
	long object_index, long model_index, transform4x3f const *nodes, byte const *region_sections,
	long detail_level, bool skip_node_completion, s_render_model_matrix_set *matrix_set);

#endif

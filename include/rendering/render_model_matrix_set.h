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

/* Each index is the section chosen for one model region at the requested detail level, or NONE. */
struct s_model_region_sections
{
	signed char section_indices[k_model_region_limit];

	/* Builds the matrix set for the selected sections and returns its frame memory handle, or NONE
	   if allocation fails. Writes the required matrix count to matrix_count even on failure.
	   Reserves extra_bytes after the set. The selected sections must already be loaded. */
	long build_node_matrices(long render_model_index, byte detail_level, transform4x3f const *nodes, long *matrix_count, long extra_bytes);
};

/* Vertex shaders read three rows of four numbers per node, with the position in the last column. */
struct s_node_matrix
{
	real rows[k_node_matrix_rows][k_node_matrix_columns];
};
CHECK_SIZE(s_node_matrix, 0x30);

/* The base matrices precede the copies for individual regions. Normally the base contains one matrix
   per model node followed by the blends for this detail level. Each blend is a weighted sum of up to
   four node matrices. With k_render_model_has_region_nodes_flag, only the first node matrix stays in
   the base. The renderer makes the region copies from the full set.
   Each entry in region_matrix_ranges gives the first matrix index and the count for one region.
   An omitted region gets (0, 0).
   A section without a node list starts at matrix 0 and uses its stated node count, or up to
   the first 40 model nodes if that count is zero. */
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

/* Builds node and blend matrices for this detail level, then copies matrices in each visible section's
   node order. Sections must be resident. Unless skip_node_completion is set or object_index is NONE,
   the renderer checks whether these sections need nodes that the last pose left out.
   Completing those nodes can update the supplied node matrices in place. */
void __fastcall render_model_build_matrix_set(
	long object_index, long render_model_index, transform4x3f const *nodes, byte const *region_sections,
	long detail_level, bool skip_node_completion, s_render_model_matrix_set *matrix_set);

#endif

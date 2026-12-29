/* The matrices that transform the vertices of a render model. */

#ifndef RENDER_MODEL_MATRICES_H
#define RENDER_MODEL_MATRICES_H

#include "base_definitions.h"

struct s_node_matrix;
struct transform4x3f;

/* Counts the matrices to reserve at detail_level (0 through 5). The base includes nodes and blends,
   or just the first matrix for a model with per-region nodes. Each region adds its section's own
   node count, or zero for k_no_render_model_section. */
long __fastcall render_model_count_matrices(long model_index, long detail_level, byte const *region_sections);

/* Builds the matrix of each node, relative to its default pose and with its scale multiplied in, in the
   form that vertex shaders read. Returns the number of nodes. */
long __fastcall render_model_build_vertex_matrices(
	long model_index, s_node_matrix *matrices, transform4x3f const *nodes);

#endif

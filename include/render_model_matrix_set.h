/* Puts together all the matrices a render model is drawn with: those of its nodes, the blends of several
   nodes, and for each region the selection that its section uses. */

#ifndef RENDER_MODEL_MATRIX_SET_H
#define RENDER_MODEL_MATRIX_SET_H

#include "base_definitions.h"

struct transform4x3f;
struct s_render_model_matrix_set;

/* Builds the matrices of the nodes, blended nodes and shown sections of a model from the places of its
   nodes. */
void __fastcall render_model_build_matrix_set(
	long object_index, long model_index, transform4x3f const *nodes, byte const *region_sections,
	long detail_level, bool skip_node_completion, s_render_model_matrix_set *matrix_set);

#endif

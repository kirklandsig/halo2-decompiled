/* Reading the position of a vertex of a render model and the node that it moves with. */

#ifndef RENDER_MODEL_VERTEX_POSITIONS_H
#define RENDER_MODEL_VERTEX_POSITIONS_H

#include "base_definitions.h"

struct s_mesh_vertex_source;
struct s_vertex_position_bounds;
union point3f;

/* Reads the position of a vertex and, if node is given, the node that it moves with, 0 where the format
   has none. Only the packed formats use the bounds. An unknown format gives the origin. */
void __fastcall render_model_read_vertex_position(
	s_mesh_vertex_source const *source, long index, s_vertex_position_bounds const *bounds, point3f *point,
	long *node);

#endif

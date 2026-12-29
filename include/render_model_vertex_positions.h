/* Reads the position of a vertex of a render model and the number of its node. A node is a part of the model that
   animation moves, and the vertex moves with it. */

#ifndef RENDER_MODEL_VERTEX_POSITIONS_H
#define RENDER_MODEL_VERTEX_POSITIONS_H

#include "base_definitions.h"

struct s_draw_geometry;
struct s_vertex_position_bounds;
union point3f;

/* Reads the position of a vertex and, if node is given, the number of its node, 0 where the format has
   none. In a section with a node list the number is an index into that list, not into the nodes of the
   model. bounds is the vertex_bounds of the render model. Only the packed formats use the bounds.
   An unknown format gives the origin. */
void __fastcall render_model_read_vertex_position(
	s_draw_geometry const *source, long index, s_vertex_position_bounds const *bounds, point3f *point,
	long *node);

#endif

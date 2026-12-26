/* Building collision shapes around faces, edges and vertices for an upright capsule.
   Each kind of shape stops accumulating when its array fills. */

#ifndef COLLISION_SHAPE_CONSTRUCTION_H
#define COLLISION_SHAPE_CONSTRUCTION_H

#include "base_definitions.h"

union point3f;
struct plane3f;
struct s_collision_shape_collection;
struct s_collision_bsp_geometry;
struct transform4x3f;
struct s_line_list;

/* Projects count vertices onto two axes. The caller must keep count within k_prism_vertex_limit.
   The prism extends by thickness along the normal. Downward faces move down by height when positive. */
void __fastcall collision_add_polygon_prism(
	real thickness, short count, point3f const *points, plane3f const *plane, real height, long object_index,
	long bsp_key, long surface_index, byte surface_flags, byte breakable_index, short material_index,
	s_collision_shape_collection *collection);

/* Adds a sphere at the vertex or, for positive height, an upright capsule reaching down from it.
   Takes the surface properties from the first edge's forward face. list is the sphere and cylinder
   part of the shape collection. A NULL matrix means the vertex is already in world space. */
void __fastcall collision_bsp_build_vertex_capsule(
	s_collision_bsp_geometry const *source, long vertex_index, transform4x3f const *matrix, real height,
	real radius, long object_index, long bsp_key, s_line_list *list);

/* Skips joins with identical oriented plane indices and rejects concave folds within a tolerance.
   Adds a cylinder with the forward face's properties. Positive height adds a lowered copy and,
   if the edge spans at least 0.0001 world units in XY, two side faces.
   A NULL matrix means the edge is already in world space. */
void __fastcall collision_bsp_add_edge(
	s_collision_bsp_geometry const *source, long edge_index, transform4x3f const *matrix, real height,
	real radius, long object_index, long bsp_key, s_collision_shape_collection *collection);

#endif

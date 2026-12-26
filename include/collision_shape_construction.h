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

/* Projects up to k_prism_vertex_limit vertices onto two axes. The prism extends by thickness
   along the normal. Downward faces move down by height when it is positive. */
void __fastcall collision_add_polygon_prism(
	real thickness, short count, point3f const *points, plane3f const *plane, real height, long object_index,
	long bsp_key, long surface_index, byte surface_flags, byte breakable_index, short material_index,
	s_collision_shape_collection *collection);

/* Adds a vertex of the BSP as a sphere or, with a height, as an upright capsule that reaches down from it.
   matrix places the BSP in the world, or is null if it is there already. */
void __fastcall collision_bsp_build_vertex_capsule(
	s_collision_bsp_geometry const *source, long vertex_index, transform4x3f const *matrix, real height,
	real radius, long object_index, long bsp_key, s_line_list *list);

/* Skips flat joins and concave folds. For an exposed edge adds a cylinder and, for positive
   height, a lowered copy and side faces. A NULL matrix means the edge is already in world space. */
void __fastcall collision_bsp_add_edge(
	s_collision_bsp_geometry const *source, long edge_index, transform4x3f const *matrix, real height,
	real radius, long object_index, long bsp_key, s_collision_shape_collection *collection);

#endif

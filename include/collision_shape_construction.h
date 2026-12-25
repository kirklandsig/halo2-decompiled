/* Adds collision shapes to a shape collection: prisms for surfaces, cylinders for edges, and spheres or
   upright capsules for vertices. */

#ifndef COLLISION_SHAPE_CONSTRUCTION_H
#define COLLISION_SHAPE_CONSTRUCTION_H

#include "base_definitions.h"

union point3f;
struct plane3f;
struct s_collision_shape_buffer;
struct s_collision_bsp_geometry;
struct transform4x3f;
struct s_line_list;

/* Adds a polygon to the collection as a prism. The fields 00 to 0e are the object, the packed key of the
   BSP, the surface, its flags, its breakable surface number and its material. */
void __fastcall collision_add_polygon_prism(
	real thickness, short count, point3f const *points, plane3f const *plane, real height, long field_00,
	long bsp_key, long surface_index, byte surface_flags, byte breakable_index, short material_index,
	s_collision_shape_buffer *collection);

/* Adds a vertex of the BSP as a sphere or, with a height, as an upright capsule that reaches down from it.
   matrix places the BSP in the world, or is null if it is there already. */
void __fastcall collision_bsp_build_vertex_capsule(
	s_collision_bsp_geometry const *source, long index, transform4x3f const *matrix, real height,
	real radius, long field_00, long bsp_key, s_line_list *list);

/* Skips edges between faces with identical oriented plane indices (first_material and second_material). */
void __fastcall collision_bsp_add_edge(
	s_collision_bsp_geometry const *source, long edge_index, transform4x3f const *matrix, real height,
	real radius, long object_index, long bsp_position, s_collision_shape_buffer *collection);

#endif

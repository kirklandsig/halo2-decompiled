/* Building collision shapes around faces, edges and vertices for an upright capsule.
   The shapes are grown by the size of the capsule, so that a test of the center of its lower end is enough.
   In the builders for faces, edges and vertices, height is the distance between the centers of the capsule's
   ends, and radius or thickness is its radius.
   Each kind of shape stops accumulating when its array fills. */

#ifndef COLLISION_SHAPE_CONSTRUCTION_H
#define COLLISION_SHAPE_CONSTRUCTION_H

#include "base_definitions.h"
#include "layout_checks.h"

union point3f;
struct plane3f;
struct s_collision_shape_collection;
struct s_collision_bsp_surface_view;
struct s_collision_bsp_edge;
struct s_collision_bsp_vertex;
struct transform4x3f;

/* A collision tree (BSP) as the shape builders read it. The high bit of a surface's plane index
   reverses the plane. The builders follow edges to the vertices of each face.
   The level's s_bsp3d in structure_geometry.h has the same layout. */
struct s_collision_bsp_geometry
{
	byte node_data[8];
	long plane_count;
	plane3f *planes;
	byte leaves_references_and_bsp2d[0x18];
	long surface_count;
	s_collision_bsp_surface_view *surfaces;
	long edge_count;
	s_collision_bsp_edge *edges;
	long vertex_count;
	s_collision_bsp_vertex *vertices;
};

CHECK_SIZE(s_collision_bsp_geometry, 0x40);
CHECK_OFFSET(s_collision_bsp_geometry, planes, 0xc);
CHECK_OFFSET(s_collision_bsp_geometry, surfaces, 0x2c);
CHECK_OFFSET(s_collision_bsp_geometry, edges, 0x34);
CHECK_OFFSET(s_collision_bsp_geometry, vertices, 0x3c);

/* Adds a prism for a polygon and stores its outline by projecting count vertices onto two axes.
   The caller must keep count within k_prism_vertex_limit. The prism extends by thickness along the normal.
   If height is positive, downward faces move down by height. */
void __fastcall collision_add_polygon_prism(
	real thickness, short count, point3f const *points, plane3f const *plane, real height, long object_index,
	long bsp_key, long surface_index, byte surface_flags, byte breakable_index, short material_index,
	s_collision_shape_collection *collection);

/* Adds a sphere at the vertex or, for positive height, an upright capsule reaching down from it.
   Takes the surface properties from the first edge's forward face. Uses only the spheres and
   cylinders in list. A NULL matrix means the vertex is already in world space. */
void __fastcall collision_bsp_build_vertex_capsule(
	s_collision_bsp_geometry const *source, long vertex_index, transform4x3f const *matrix, real height,
	real radius, long object_index, long bsp_key, s_collision_shape_collection *list);

/* Adds a cylinder around a BSP edge using the forward face's properties.
   Skips an edge between two faces with identical oriented plane indices.
   Rejects a concave edge beyond a tolerance of 0.0001.
   Positive height adds a lowered copy and, if the edge spans at least 0.0001 world units in XY,
   two side faces. A NULL matrix means the edge is already in world space. */
void __fastcall collision_bsp_add_edge(
	s_collision_bsp_geometry const *source, long edge_index, transform4x3f const *matrix, real height,
	real radius, long object_index, long bsp_key, s_collision_shape_collection *collection);

/* Adds a sphere at position. Positive height adds a second sphere that far below it and a joining cylinder.
   Each part carries the same surface and object information. Parts that do not fit are skipped. */
void __fastcall collision_add_vertical_capsule(
	real height, real radius, s_collision_shape_collection *list, long object_index, long bsp_key, long surface_index,
	byte surface_flags, byte breakable_index, point3f const *position, short material_index);

#endif

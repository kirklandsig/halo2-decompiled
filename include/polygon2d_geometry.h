/* Convex hulls, clipping and containment tests for portals, decals and breakable surfaces.
   List the corners of a convex boundary counterclockwise so its interior lies to the left of each edge. */

#ifndef POLYGON2D_GEOMETRY_H
#define POLYGON2D_GEOMETRY_H

#include "base_definitions.h"

union point3f;
struct point2f;
struct plane2f;  /* A line in the plane, given by its normal and distance (vector_magnitudes.h). */

/* Writes the convex hull of the first 48 points in the xy plane. Returns the number of corners,
   or zero if fewer than three form a hull. */
long __fastcall polygon2d_build_xy_hull(long count, point3f const *points, point2f *hull);

/* Returns true if the point is inside the convex polygon or no more than the radius outside
   each edge line. Near a corner, a point farther than the radius from the polygon can still pass. */
bool __fastcall polygon2d_is_point_within_margin(
	point2f const *point, real radius, short count, point2f const *points);

/* Returns true if the point passes every edge test for the convex polygon.
   Each edge's cross product with the offset to the point must be at least -epsilon.
   A positive epsilon admits points outside an edge by up to epsilon divided by its length. */
bool __fastcall polygon2d_is_point_inside(
	point2f const *points, short count, point2f const *point, real epsilon);

/* Clips a nonempty polygon at the line, keeping the side the normal points to, and returns the number
   of vertices left. In place, the input limit is 512 vertices. If the output is full before the next
   vertex is added, the function restores the input and returns NONE. Otherwise the result is zero
   if no vertex is beyond epsilon on the retained side. If at least one is beyond epsilon on that
   side and none is beyond epsilon on the discarded side, the original polygon is restored.
   A split leaving fewer than three vertices gives zero.
   The output must hold the original points. Optional point_mask has one bit per vertex, so only 32 fit.
   A retained vertex takes its old bit along to its new index. A new intersection sets its bit.
   Optional clipped records a crossing even if the intersection merges with a neighbor within epsilon.
   Restoring the original vertices does not restore the mask. */
short __fastcall polygon2d_clip_with_vertex_mask(
	point2f *output, short count, point2f const *points, plane2f const *plane, short capacity,
	dword *point_mask, bool *clipped, real epsilon);

/* Clips the polygon to the inside of the convex polygon clip, one edge after the other, and returns the number
   of vertices left. Ignores edges shorter than 0.0001.
   Each cut takes at most 128 input vertices and treats distances within epsilon as on the line.
   A split writes at most capacity vertices and returns the number written. An uncut polygon is
   copied in full regardless of capacity. With no clip edges, output is untouched. */
short __fastcall polygon2d_clip_to_polygon(
	short count, point2f const *points, short clip_count, point2f const *clip, short capacity,
	point2f *output, real epsilon);

#endif

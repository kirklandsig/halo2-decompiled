/* Convex hulls, clipping and containment tests for portals, decals and breakable surfaces.
   List the corners of a convex boundary counterclockwise so its interior lies to the left of each edge. */

#ifndef POLYGON2D_GEOMETRY_H
#define POLYGON2D_GEOMETRY_H

#include "base_definitions.h"

union point3f;
struct point2f;
struct plane2f;

/* Writes the convex hull of the first 48 points in the xy plane. Returns the number of corners,
   or zero if fewer than three form a hull. */
long __fastcall polygon2d_build_xy_hull(long count, point3f const *points, point2f *hull);

/* Whether the point is inside the convex polygon or outside it by no more than the radius. The distance is
   measured to the line through each edge, so near a corner a point a little farther away still passes. */
bool __fastcall polygon2d_is_point_within_margin(
	point2f const *point, real radius, short count, point2f const *points);

/* Whether the point lies on the inner side of every edge of the convex polygon. The epsilon is compared
   with a cross product, so it is a distance times the length of the edge. */
bool __fastcall polygon2d_is_point_inside(
	point2f const *points, short count, point2f const *point, real epsilon);

/* Keeps the side the normal points to. Returns the vertex count, zero if no vertex is beyond epsilon
   on that side, or NONE on overflow. Allow room for the original points even on overflow. In place,
   the input limit is 512. Optional point_mask carries old bits forward and marks new intersections.
   Optional clipped records a crossing even if the intersection merges with a neighbor within epsilon.
   Restoring the original vertices does not restore the mask. */
short __fastcall polygon2d_clip_with_vertex_mask(
	point2f *output, short count, point2f const *points, plane2f const *plane, short capacity,
	dword *point_mask, bool *clipped, real epsilon);

/* Returns the count after clipping to each edge of clip, ignoring edges shorter than 0.0001.
   Each cut takes up to 128 vertices and treats distances within epsilon as on the line. An uncut
   polygon is copied in full regardless of capacity. With no clip edges, output is untouched. */
short __fastcall polygon2d_clip_to_polygon(
	short count, point2f const *points, short clip_count, point2f const *clip, short capacity,
	point2f *output, real epsilon);

#endif

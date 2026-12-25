/* Polygons in the plane: convex hulls, clipping against a line or a convex polygon, and tests whether a
   point is inside. */

#ifndef POLYGON2D_GEOMETRY_H
#define POLYGON2D_GEOMETRY_H

#include "base_definitions.h"

union point3f;
struct point2f;
struct plane2f;

/* Builds the convex hull of the x and y coordinates of the points; points after the 48th are left out. */
long __fastcall polygon2d_build_xy_hull(long count, point3f const *points, point2f *hull);

/* Whether the point is inside the convex polygon or outside it by no more than the radius. The distance is
   measured to the line through each edge, so near a corner a point a little farther away still passes. */
bool __fastcall polygon2d_is_point_within_margin(
	point2f const *point, real radius, short count, point2f const *points);

/* Whether the point lies on the inner side of every edge of the convex polygon. The epsilon is compared
   with a cross product, so it is a distance times the length of the edge. */
bool __fastcall polygon2d_is_point_inside(
	point2f const *points, short count, point2f const *point, real epsilon);

/* Clips a nonempty polygon to the side the normal points to. */
short __fastcall polygon2d_clip_with_vertex_mask(
	point2f *output, short count, point2f const *points, plane2f const *plane, short capacity,
	dword *point_mask, bool *clipped, real epsilon);

/* Clips against each edge of the convex polygon, skipping edges shorter than 0.0001. Each call to
   polygon2d_clip_to_line takes at most 128 input points and never returns NONE. */
short __fastcall polygon2d_clip_to_polygon(
	short count, point2f const *points, short clip_count, point2f const *clip, short capacity,
	point2f *output, real epsilon);

#endif

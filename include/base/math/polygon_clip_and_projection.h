/* Clips polygons against a plane, projects points by dropping one coordinate and restores
   the omitted coordinate from the plane. */

#ifndef POLYGON_CLIP_AND_PROJECTION_H
#define POLYGON_CLIP_AND_PROJECTION_H

#include "base_definitions.h"

struct plane3f;
union point3f;
union vector3f;

/* Clips a polygon against a plane and returns the number of points written to out, up to maximum_count.
   points and out must be separate arrays. With keep_inside, points stay at signed distances of at least
   tolerance. Otherwise they stay at distances strictly below -tolerance.
   Each crossing adds a point on the corresponding boundary. Writing stops when out is full. */
long __fastcall polygon_clip_to_plane(
	plane3f const *plane, bool keep_inside, real tolerance, long point_count, point3f const *points,
	long maximum_count, point3f *out);

/* Restores the coordinate omitted by point3f_project_along_axis and returns out.
   Use the same axis and side as for the projection. point and out must be separate.
   The two given coordinates return to their axes. The third is solved from the plane (normal followed
   by distance), or set to zero if the omitted normal component is below 0.0001 in magnitude. */
real *__fastcall plane_unproject_point(real const *plane, real const *point, short axis, byte side, real *out);

/* Drops coordinate axis (0, 1 or 2) from point, writes the other two coordinates to out and returns out.
   Pass side 1 when the plane's normal has a positive component along that axis and 0 otherwise to preserve
   the polygon's winding. */
real *__fastcall point3f_project_along_axis(real const *point, short axis, byte side, real *out);

#endif

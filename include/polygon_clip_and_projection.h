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

/* Turns a point that point3f_project_along_axis gave back into the point on the plane and returns out. axis and
   side must be those of the projection, and point and out must be separate. The two coordinates go back to their
   axes and the third is solved from the plane (normal followed by distance). It is zero if the omitted normal
   component is below 0.0001 in magnitude. */
real *__fastcall plane_unproject_point(real const *plane, real const *point, short axis, byte side, real *out);

/* Drops coordinate axis (0, 1 or 2) from point, writes the other two coordinates to out and returns out.
   Pass side 1 when the plane's normal has a positive component along that axis and 0 otherwise to preserve
   the polygon's winding. */
real *__fastcall point3f_project_along_axis(real const *point, short axis, byte side, real *out);

#endif

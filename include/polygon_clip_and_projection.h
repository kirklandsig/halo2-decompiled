/* Clipping polygons and projecting points onto a plane, and the reach of a two-bone chain. */

#ifndef POLYGON_CLIP_AND_PROJECTION_H
#define POLYGON_CLIP_AND_PROJECTION_H

#include "base_definitions.h"

struct plane3f;
union point3f;
union vector3f;

/* Returns the number of points written, up to maximum_count. With keep_inside, retain signed
   distances at least tolerance. Otherwise retain distances strictly below -tolerance.
   Each crossing adds a point on the corresponding boundary. Writing stops when out is full. */
long __fastcall polygon_clip_to_plane(
	plane3f const *plane, bool keep_inside, real tolerance, long point_count, point3f const *points,
	long maximum_count, point3f *out);

/* Returns out with the two projected coordinates restored to their axes and the third solved from
   the plane (normal followed by distance). Uses zero if the omitted normal component is below
   0.0001 in magnitude. Use the same axis and side as for projection. */
real *__fastcall plane_unproject_point(real const *plane, real const *point, short axis, byte side, real *out);

/* Returns out with axis 0, 1 or 2 omitted. Pass side 1 for a positive normal component and 0
   otherwise to preserve the polygon's winding. */
real *__fastcall point3f_project_along_axis(real const *point, short axis, byte side, real *out);

#endif

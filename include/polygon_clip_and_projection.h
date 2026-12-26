/* Clipping polygons and projecting points onto a plane, plus vector normalization
   and the reach of a two-bone chain. */

#ifndef POLYGON_CLIP_AND_PROJECTION_H
#define POLYGON_CLIP_AND_PROJECTION_H

#include "base_definitions.h"

struct plane3f;
union point3f;
struct transform4x3f;
union vector3f;

/* Returns the number of points written, up to maximum_count. With keep_inside, retain signed
   distances at least tolerance. Otherwise retain distances strictly below -tolerance.
   Each crossing adds a point on the corresponding boundary. Writing stops when out is full. */
long __fastcall polygon_clip_to_plane(
	plane3f const *plane, bool keep_inside, real tolerance, long point_count, point3f const *points,
	long maximum_count, point3f *out);

/* Bends both bones in the plane through the root, the old middle joint and the target.
   Pulls the target within 98% of full reach and copies it to end. Leaves all transforms alone
   if either bone or the distance from root to target has squared length at most 0.0001. */
void __fastcall two_bone_chain_reach_target(
	transform4x3f *target, transform4x3f *end, transform4x3f *root, transform4x3f *mid);

/* Returns the old length. Below 0.0001, copies fallback into vector and returns zero. */
real __fastcall vector3f_normalize_or_default(vector3f *vector, vector3f const *fallback);

/* Returns out with the two projected coordinates restored to their axes and the third solved from
   the plane (normal followed by distance). Uses zero if the omitted normal component is below
   0.0001 in magnitude. Use the same axis and side as for projection. */
real *__fastcall plane_unproject_point(real const *plane, real const *point, short axis, byte side, real *out);

/* Returns out with axis 0, 1 or 2 omitted. Pass side 1 for a positive normal component and 0
   otherwise to preserve the polygon's winding. */
real *__fastcall point3f_project_along_axis(real const *point, short axis, byte side, real *out);

#endif

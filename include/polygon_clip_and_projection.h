/* Geometry helpers in space: clipping a polygon against a plane, bending a chain of two bones to a target,
   and turning points in space into two coordinates and back by leaving out one axis. */

#ifndef POLYGON_CLIP_AND_PROJECTION_H
#define POLYGON_CLIP_AND_PROJECTION_H

#include "base_definitions.h"

struct plane3f;
union point3f;
struct transform4x3f;
union vector3f;

/* Clips a polygon against a plane and returns the number of points written, at most maximum_count. */
long __fastcall polygon_clip_to_plane(
	plane3f const *plane, bool keep_inside, real tolerance, long point_count, point3f const *points,
	long maximum_count, point3f *out);

/* Bends both bones in the plane through the root, the old middle joint and the target. */
void __fastcall two_bone_chain_reach_target(
	transform4x3f *target, transform4x3f *end, transform4x3f *root, transform4x3f *mid);

/* Scales a vector to length 1 and returns its old length, or makes it the fallback and returns 0 when it
   is too short. */
real __fastcall vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);

/* Finds the point on the plane whose two coordinates point3f_project_along_axis gives with the same axis
   and side. The third coordinate is 0 when the plane runs almost along the axis. */
real *__fastcall plane_unproject_point(real const *plane, real const *point, short axis, byte side, real *out);

/* Leaves out one axis of a point and writes the other two coordinates, in the order that
   g_projection_axis_order_table gives for the side. */
real *__fastcall point3f_project_along_axis(real const *point, short axis, byte side, real *out);

#endif

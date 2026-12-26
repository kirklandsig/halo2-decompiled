/* A camera sees what lies in its frustum, a pyramid with the eye at its tip. This header builds one behind a
   rectangle of a camera and projects frustums, spheres and line segments onto a view, which gives the part of the
   picture that they cover. */

#ifndef FRUSTUM_PROJECTION_H
#define FRUSTUM_PROJECTION_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_frustum_camera_view;
struct box2f;
struct s_view_frustum;
struct s_projection_clip_bounds;

/* A minimum and a maximum for each axis, in the order x, y, z. The bounds of a frustum are in world coordinates.
   Those of a projection have x and y at a depth of 1 in front of the camera and z in camera space. The empty bounds
   hold the largest number in each minimum and the lowest in each maximum. */
struct s_bounds3d
{
	real x0, x1, y0, y1, z0, z1;
};

enum { k_projected_frustum_maximum_hull_points = 12 };

/* What frustum_project_onto_view gives: the bounds of the projection and, if asked for, its convex hull. The hull
   uses the projected points before the rectangle limits the bounds. */
struct s_projected_frustum
{
	s_bounds3d bounds;
	s_bounds3d unused_bounds; /* Projection leaves these bounds empty. */
	point2f hull[k_projected_frustum_maximum_hull_points];
	short hull_count;
};
CHECK_SIZE(s_projected_frustum, 0x94);

/* A view of s_planar_camera in visible_clusters.h. Here matrix is the camera's inverse, from world to
   camera space. The camera looks down its negative z axis. The two origins are the first far corner
   and the eye of its volume. margin is the volume's distance, added to the caller's near clip distance. */
struct s_planar_camera_view
{
	byte unknown00[4];
	transform4x3f matrix;
	byte unknown38[0x54 - 0x38];
	point3f backward_direction;
	byte unknown60[0x84 - 0x60];
	byte has_far_clip;
	byte clips_segments_at_depth;
	byte unknown86[0xb0 - 0x86];
	real margin;
	vector3f far_plane_origin;
	byte unknownc0[0xe4 - 0xc0];
	vector3f near_plane_origin;
};
CHECK_OFFSET(s_planar_camera_view, matrix, 0x04);
CHECK_OFFSET(s_planar_camera_view, has_far_clip, 0x84);
CHECK_OFFSET(s_planar_camera_view, margin, 0xb0);
CHECK_OFFSET(s_planar_camera_view, near_plane_origin, 0xe4);

extern s_bounds3d *g_real_math_empty_bounds3d;

/* Projects a sphere onto a view and writes the bounds of its picture at unit depth, which is a depth of 1. Returns
   false for a sphere wholly behind the eye. An unbounded edge gets -10000 or 10000. Both camera z bounds are capped
   at -1.52588e-5. */
bool __fastcall view_project_sphere(const s_planar_camera_view *view, const point3f *center, s_bounds3d *bounds, real radius);

/* Builds the corners, bounds, planes and edge directions of the frustum behind a rectangle of a camera.
   The rectangle is at depth 1. Returns false for an empty rectangle. Leaves cluster_index, plane_index and
   distance to the caller. frustum_project_onto_view reads plane_index. */
bool __fastcall frustum_build_from_camera(
	s_frustum_camera_view const *camera, long camera_index, box2f const *rectangle, s_view_frustum *result);

/* Projects a frustum onto a view and writes the bounds of its picture, trimmed to the clip rectangle. Returns false
   unless at least two segments survive the clipping and their bounds touch or overlap that rectangle.
   Takes the eight edges of the pyramid if source->plane_index is NONE, otherwise the twelve edges of the part behind
   that plane, which holds a portal (an opening between two rooms of the level). The optional hull uses the points
   before the x and y bounds are trimmed. */
bool __fastcall frustum_project_onto_view(
	s_view_frustum const *source, s_planar_camera_view *view, s_projection_clip_bounds const *clip,
	s_projected_frustum *result, bool make_hull);

/* Clips line segments at the near and far planes that the last two arguments enable and projects what is left onto
   the view. Returns true if any segment survives. Writes the bounds and optionally the surviving endpoints and their
   count. x and y are projected at unit depth. z keeps its camera-space value.
   point_count counts endpoints in pairs, up to 32 points. margin adds to the near plane distance.
   Far clipping also requires a far clip or depth clipping on the view. */
bool __fastcall view_clip_and_project_segments(
	s_planar_camera_view *view, real margin, const point3f *points, long point_count, point3f *projected_points,
	short *projected_count, s_bounds3d *bounds, bool clip_near, bool clip_far);

#endif

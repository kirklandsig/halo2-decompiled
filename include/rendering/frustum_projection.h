/* A camera sees what lies in its frustum, a pyramid with the eye at its tip. This header builds one behind a
   rectangle of a camera and projects frustums, spheres and line segments onto a view, which gives the part of the
   picture that they cover. A projected point has x and y as they are at a depth of 1 in front of the camera. */

#ifndef FRUSTUM_PROJECTION_H
#define FRUSTUM_PROJECTION_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* The functions below take other views of two records in visible_clusters.h, and callers cast to them.
   s_frustum_camera_view and s_planar_camera_view are views of s_planar_camera. s_view_frustum is a view of
   s_view_volume. s_projection_clip_bounds is one too, for just its rectangle and distance. */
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

/* frustum_project_onto_view gives the projected bounds and optionally the convex hull.
   The hull is the smallest convex outline around the projected points. It uses the points
   before the rectangle limits the bounds. */
struct s_projected_frustum
{
	s_bounds3d bounds;
	s_bounds3d unused_bounds; /* Projection leaves these bounds empty. */
	point2f hull[k_projected_frustum_maximum_hull_points];
	short hull_count;
};
CHECK_SIZE(s_projected_frustum, 0x94);

/* The camera of a view that things are projected onto: s_planar_camera of visible_clusters.h, with names for
   just the fields that the projection reads. The camera looks down its negative z axis.
   volume_distance, far_corner and eye belong to the camera's s_view_volume. */
struct s_planar_camera_view
{
	byte orthogonal_flag_and_padding[4];
	transform4x3f inverse; /* world to camera */
	byte camera_scale_and_first_two_axes[0x54 - 0x38];
	vector3f backward_direction; /* The camera-to-world matrix maps positive z back toward the eye. */
	byte camera_position_and_near_clip[0x84 - 0x60];
	byte has_far_plane;
	byte clips_far_segments;
	byte far_clip_and_volume_prefix[0xb0 - 0x86];
	real volume_distance; /* added to the caller's margin for the near clip distance */
	vector3f far_corner; /* the first of four, a point of the far plane */
	byte other_far_corners[0xe4 - 0xc0];
	vector3f eye;
};
CHECK_OFFSET(s_planar_camera_view, inverse, 0x04);
CHECK_OFFSET(s_planar_camera_view, backward_direction, 0x54);
CHECK_OFFSET(s_planar_camera_view, has_far_plane, 0x84);
CHECK_OFFSET(s_planar_camera_view, volume_distance, 0xb0);
CHECK_OFFSET(s_planar_camera_view, eye, 0xe4);

extern s_bounds3d *g_real_math_empty_bounds3d;

/* Projects a sphere onto a view and writes the bounds of its picture. Returns false and leaves the bounds
   unchanged if the sphere lies wholly behind the eye. An edge past either 90-degree limit gets -10000
   or 10000. At the limit the function still takes the tangent. Both bounds apply when the eye lies
   in or on the projected circle. Both camera z bounds are capped at -1.52588e-5. */
bool __fastcall view_project_sphere(const s_planar_camera_view *view, const point3f *center, s_bounds3d *bounds, real radius);

/* Builds the frustum behind a rectangle of the camera's picture, given at depth 1.
   Returns false and builds nothing if the rectangle is empty.
   Builds the corners, bounds, planes and edge directions. Leaves cluster_index, plane_index and
   distance to the caller. frustum_project_onto_view reads plane_index. */
bool __fastcall frustum_build_from_camera(
	s_frustum_camera_view const *camera, long camera_index, box2f const *rectangle, s_view_frustum *result);

/* Projects a frustum onto a view and writes the bounds of its picture, with x and y trimmed to the clip
   rectangle. Returns true if at least two frustum edges survive clipping and their bounds touch or overlap
   that rectangle, and false with empty bounds otherwise.
   Takes the eight edges of the pyramid if source->plane_index is NONE. Otherwise it takes the twelve
   edges of the part behind the portal plane. A portal is an opening between two rooms of the level.
   The optional hull uses the projected points before the x and y bounds are trimmed. */
bool __fastcall frustum_project_onto_view(
	s_view_frustum const *source, s_planar_camera_view *view, s_projection_clip_bounds const *clip,
	s_projected_frustum *result, bool make_hull);

/* Clips line segments at the near and far planes of a view, projects what is left and writes its bounds.
   Returns true if any segment survives clipping. clip_near and clip_far enable the two planes. Far clipping
   also requires has_far_plane or clips_far_segments on the view. margin adds to the near plane distance.
   point_count counts endpoints in pairs, up to 32 points. The surviving endpoints and their count
   are optional outputs. x and y are projected at unit depth. z keeps its camera-space value. */
bool __fastcall view_clip_and_project_segments(
	s_planar_camera_view *view, real margin, const point3f *points, long point_count, point3f *projected_points,
	short *projected_count, s_bounds3d *bounds, bool clip_near, bool clip_far);

#endif

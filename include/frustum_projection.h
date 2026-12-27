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

/* A view of s_planar_camera in visible_clusters.h. Here matrix is the camera's inverse, from world to
   camera space. The camera looks down its negative z axis. The two origins are the first far corner
   and the eye of its volume. margin is the volume's distance, added to the caller's near clip distance. */
struct s_planar_camera_view
{
	byte orthogonal_flag_and_padding[4];
	transform4x3f matrix;
	byte camera_scale_and_first_two_axes[0x54 - 0x38];
	vector3f backward_direction; /* The camera-to-world matrix maps positive z back toward the eye. */
	byte camera_position_and_near_clip[0x84 - 0x60];
	byte has_far_clip;
	byte clips_segments_at_depth;
	byte far_clip_and_volume_prefix[0xb0 - 0x86];
	real margin;
	vector3f far_plane_origin;
	byte other_far_corners[0xe4 - 0xc0];
	vector3f near_plane_origin;
};
CHECK_OFFSET(s_planar_camera_view, matrix, 0x04);
CHECK_OFFSET(s_planar_camera_view, backward_direction, 0x54);
CHECK_OFFSET(s_planar_camera_view, has_far_clip, 0x84);
CHECK_OFFSET(s_planar_camera_view, margin, 0xb0);
CHECK_OFFSET(s_planar_camera_view, near_plane_origin, 0xe4);

extern s_bounds3d *g_real_math_empty_bounds3d;

/* Returns true and writes the sphere's projected bounds at a depth of 1 unless the sphere lies wholly
   behind the eye. In that case it returns false and leaves the bounds unchanged.
   An unbounded edge gets -10000 or 10000. Both camera z bounds are capped at -1.52588e-5. */
bool __fastcall view_project_sphere(const s_planar_camera_view *view, const point3f *center, s_bounds3d *bounds, real radius);

/* Returns true and builds the frustum if the camera rectangle has positive width and height.
   An empty rectangle gives false. The rectangle is at depth 1.
   Builds the corners, bounds, planes and edge directions. Leaves cluster_index, plane_index and
   distance to the caller. frustum_project_onto_view reads plane_index. */
bool __fastcall frustum_build_from_camera(
	s_frustum_camera_view const *camera, long camera_index, box2f const *rectangle, s_view_frustum *result);

/* Returns true if at least two frustum edges survive clipping and their projected bounds touch or overlap
   the clip rectangle. Writes the projected bounds and trims x and y to that rectangle.
   Takes the eight edges of the pyramid if source->plane_index is NONE. Otherwise it takes the twelve
   edges of the part behind the portal plane. A portal is an opening between two rooms of the level.
   The optional hull uses the projected points before the x and y bounds are trimmed. */
bool __fastcall frustum_project_onto_view(
	s_view_frustum const *source, s_planar_camera_view *view, s_projection_clip_bounds const *clip,
	s_projected_frustum *result, bool make_hull);

/* Returns true if any segment survives clipping and writes the bounds of the surviving projections.
   The last two arguments enable clipping at the near and far planes. Far clipping also requires
   a far clip or depth clipping on the view. margin adds to the near plane distance.
   point_count counts endpoints in pairs, up to 32 points. The surviving endpoints and their count
   are optional outputs. x and y are projected at unit depth. z keeps its camera-space value. */
bool __fastcall view_clip_and_project_segments(
	s_planar_camera_view *view, real margin, const point3f *points, long point_count, point3f *projected_points,
	short *projected_count, s_bounds3d *bounds, bool clip_near, bool clip_far);

#endif

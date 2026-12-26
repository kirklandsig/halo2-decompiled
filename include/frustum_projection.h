/* Building and projecting camera frustums, spheres and line segments.
   The scoreboard also uses the player icon and connection bar drawing routines here. */

#ifndef FRUSTUM_PROJECTION_H
#define FRUSTUM_PROJECTION_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_text_widget_a;
struct s_frustum_camera_view;
struct box2f;
struct s_view_frustum;
struct s_projection_clip_bounds;
struct s_text_widget_c;
struct color4f;

/* The first four values are the bounds on the screen, x before y. The empty bounds hold the largest number in
   each minimum and the lowest in each maximum. */
struct s_bounds3d
{
	real x0, x1, y0, y1, z0, z1;
};

enum { k_projected_frustum_maximum_hull_points = 12 };

/* The optional hull uses the projected points before the rectangle limits the bounds. */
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
extern color4f *g_color_argb_red;
extern color4f *g_color_argb_green;

/* The first character is an icon code, 0 for a player and 1 for a death. Other codes draw nothing.
   Uses the colors of icon_player_index and the widget's opacity. */
void __fastcall score_row_draw_icon(s_text_widget_a const *widget);

/* Returns false for a sphere wholly behind the eye. Otherwise writes bounds at unit depth,
   using -10000 or 10000 for an unbounded edge. Both camera Z bounds are capped at -1.52588e-5. */
bool __fastcall view_project_sphere(const s_planar_camera_view *view, const point3f *point, s_bounds3d *bounds, real radius);

/* Builds the corners, bounds, planes and edge directions of the frustum behind a rectangle of a camera.
   The rectangle is at depth 1. Returns false for an empty rectangle. */
bool __fastcall frustum_build_from_camera(
	s_frustum_camera_view const *camera, long camera_index, box2f const *rectangle, s_view_frustum *result);

/* Projects eight pyramid edges if source->plane_index is NONE, otherwise twelve edges of the volume
   cut by that portal plane. Requires two surviving segments and bounds
   touching or overlapping the clip rectangle. The optional hull uses the points before trimming
   the X and Y bounds to that rectangle. */
bool __fastcall frustum_project_onto_view(
	s_view_frustum const *source, s_planar_camera_view *view, s_projection_clip_bounds const *clip,
	s_projected_frustum *result, bool make_hull);

/* point_count counts endpoints in pairs, up to 32 points. margin adds to the near plane distance.
   Far clipping also requires a far clip or depth clipping on the view. Returns true if any pair survives.
   Writes bounds and optionally the surviving endpoints and their count. X and Y are projected at
   unit depth. Z keeps its camera-space value. */
bool __fastcall view_clip_and_project_segments(
	s_planar_camera_view *view, real margin, const point3f *points, long point_count, point3f *projected_points,
	short *projected_count, s_bounds3d *bounds, bool clip_near, bool clip_far);

/* Clamps the first character to 1 through 6 bars. One bar is red, two or three are yellow,
   and four or more are green. */
void __fastcall connection_widget_draw(s_text_widget_c const *widget);

#endif

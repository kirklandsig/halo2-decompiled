/* Building and projecting camera frustums, spheres and line segments.
   The scoreboard also uses the player icon and connection bar drawing routines here. */

#ifndef FRUSTUM_PROJECTION_H
#define FRUSTUM_PROJECTION_H

#include "base_definitions.h"

struct s_text_widget_a;
struct s_view;
union point3f;
struct s_bounds3d;
struct s_frustum_camera_view;
struct box2f;
struct s_view_frustum;
struct s_projection_clip_bounds;
struct s_projected_frustum;
struct s_text_widget_c;
struct color4f;

extern s_bounds3d *g_real_math_empty_bounds3d;
extern color4f *g_color_argb_red;
extern color4f *g_color_argb_green;

/* The first character is an icon code, 0 for a player and 1 for a death. Other codes draw nothing.
   Uses the colors of icon_player_index and the widget's opacity. */
void __fastcall score_row_draw_icon(s_text_widget_a const *widget);

/* Returns false for a sphere wholly behind the eye. Otherwise writes bounds at unit depth,
   using -10000 or 10000 for an unbounded edge. Both camera Z bounds are capped at -1.52588e-5. */
bool __fastcall view_project_sphere(const s_view *view, const point3f *point, s_bounds3d *bounds, real radius);

/* Builds the corners, bounds, planes and edge directions of the frustum behind a rectangle of a camera.
   identifier is the camera index. The rectangle is at depth 1. Returns false for an empty rectangle. */
bool __fastcall frustum_build_from_camera(
	s_frustum_camera_view const *camera, long identifier, box2f const *rectangle, s_view_frustum *result);

/* Projects eight pyramid edges if source->plane_index is NONE, otherwise twelve edges of the volume
   cut by that portal plane. Requires two surviving segments and bounds
   touching or overlapping the clip rectangle. The optional hull uses the points before trimming
   the X and Y bounds to that rectangle. */
bool __fastcall frustum_project_onto_view(
	s_view_frustum const *source, s_view *view, s_projection_clip_bounds const *clip,
	s_projected_frustum *result, bool make_hull);

/* point_count counts endpoints in pairs, up to 32 points. margin adds to the near plane distance.
   Far clipping also requires a far clip or depth clipping on the view. Returns true if any pair survives.
   Writes bounds and optionally the surviving endpoints and their count. X and Y are projected at
   unit depth. Z keeps its camera-space value. */
bool __fastcall view_clip_and_project_segments(
	s_view *view, real margin, const point3f *points, long point_count, point3f *projected_points,
	short *projected_count, s_bounds3d *bounds, bool clip_near, bool clip_far);

/* Clamps the first character to 1 through 6 bars. One bar is red, two or three are yellow,
   and four or more are green. */
void __fastcall connection_widget_draw(s_text_widget_c const *widget);

#endif

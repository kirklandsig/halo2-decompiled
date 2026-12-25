/* The geometry of view frustums: building one behind a rectangle of a camera, and projecting spheres, line
   segments and other frustums onto a view. */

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

/* Draws one of two bitmaps from the globals in an icon widget of a score row, at the widget's opacity. */
void __fastcall score_row_draw_icon(s_text_widget_a const *widget);

char *__fastcall campaign_get_next_map_path();

/* Projects a sphere at unit depth unless it lies wholly behind the eye. */
bool __fastcall view_project_sphere(const s_view *view, const point3f *point, s_bounds3d *bounds, real radius);

/* Builds the corners, bounds, planes and edge directions of the frustum behind a rectangle of a camera.
   The rectangle is given at a depth of 1. Returns false if it is empty. */
bool __fastcall frustum_build_from_camera(
	s_frustum_camera_view const *camera, long identifier, box2f const *rectangle, s_view_frustum *result);

/* Projects eight pyramid edges, or twelve edges from the portal plane to the far corners for a portal. */
bool __fastcall frustum_project_onto_view(
	s_view_frustum const *source, s_view *view, s_projection_clip_bounds const *clip,
	s_projected_frustum *result, bool make_hull);

/* Clips up to 16 endpoint pairs and bounds their projections. use_plane0 enables near clipping. use_plane1
   enables far clipping only if the view has a far clip or clips segments at depth. */
bool __fastcall view_clip_and_project_segments(
	s_view *view, real margin, const point3f *points, long point_count, point3f *projected_points,
	short *projected_count, s_bounds3d *bounds, bool use_plane0, bool use_plane1);

/* Draws the quality of a player's connection as 1 to 6 bars on a black field. The first character of the
   widget's text is the number of bars: from 4 on they are green, 2 and 3 are yellow and 1 is red. */
void __fastcall connection_widget_draw(s_text_widget_c const *widget);

extern s_bounds3d *g_real_math_empty_bounds3d;
extern color4f *g_color_argb_red;
extern color4f *g_color_argb_green;

#endif

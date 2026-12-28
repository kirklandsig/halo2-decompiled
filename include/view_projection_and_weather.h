/* Places split-screen views and projects the world onto each one. The camera also guides resource
   requests, lens flares, drifting fog sheets and weather particles. This header also declares shared
   functions for rounding, absolute value, vector length and distance tests. */

#ifndef VIEW_PROJECTION_AND_WEATHER_H
#define VIEW_PROJECTION_AND_WEATHER_H

#include "base_definitions.h"

struct s_render_camera_viewport;
struct s_view_camera_fields;
struct s_camera_placement;
struct point2f;
union point3f;
struct box2f;
struct transform4x3f;

/* Grid positions and spans count columns along x and rows along y. */
struct s_view_grid_point
{
	short x, y;
};

/* Horizontal angle in radians for a camera without a placement. */
extern real g_view_default_horizontal_fov;

/* When enabled, submits visible lights' flares and beams and the sky's flares.
   A beam needs no flare. Only the first 64 sky lights are considered. */
void __fastcall lens_flares_submit_for_view(bool enabled);

/* Writes the left, right, bottom and top edges of the view in clip space and always returns true.
   A crop takes precedence over an offset. Either one, or a main menu scene, enables the detail
   override, which favors more detailed materials and textures. */
bool __fastcall render_camera_get_clip_bounds(s_render_camera_viewport const *view, real *clip_bounds);

/* Builds a camera and sets its clipping distances. It scales the placement's vertical angle and ratio
   of horizontal field of view to the default by 0.785, or with both grid arguments by 0.5 at twice the
   screen aspect ratio or 0.8 at half. A null placement uses the origin, the default angle converted
   to vertical for a 4 to 3 screen and a scale of 1. It clears the crop and preserves the offsets. */
void __fastcall view_camera_from_placement(
	s_view_camera_fields *view, s_camera_placement const *source, s_view_grid_point const *cell_extent,
	s_view_grid_point const *grid_size);

/* Rounds up to a whole number. The input's magnitude must be below 2^24. */
long __fastcall real_ceiled_to_long(real value);

/* Returns the absolute value. real_ceiling returns the smallest whole number at least as large as the input.
   real_floor returns the largest whole number no greater than the input. */
double __cdecl real_absolute_value(real value);
double __stdcall real_ceiling(real value);
double __cdecl real_floor(real value);

/* Scales a 2D vector to length one and returns its old length. A vector shorter than 0.0001 stays as it is
   and gives 0. */
real __fastcall normalize2d(point2f *vector);

/* Returns one if the distance between the points is at most the absolute value of radius, else zero. */
long __fastcall points_are_within_distance(point3f const *first_point, point3f const *second_point, real radius);

/* Finds a grid of columns and rows that holds the views and writes its width and height in cells. For two views, the
   standard layout (1) stacks them.
   Other layouts put them side by side. */
void __fastcall split_screen_choose_grid(long view_count, long layout, s_view_grid_point *grid);

/* Writes the starting cell and extent for a zero-based view index. With spare cells,
   view zero spans two columns in the standard layout or two rows otherwise. */
void __fastcall split_screen_place_view(
	long view_index, s_view_grid_point const *dimensions, s_view_grid_point *extent, long view_count, long layout,
	s_view_grid_point *cell);

/* Writes the camera transform, its inverse, the edges of the view and the projection into s_projection_storage.
   The edges give the left, right, bottom and top limits of the view one unit ahead of the camera.
   NULL clip uses the full rectangle. A zero near distance selects the camera's own clipping plane. */
void __fastcall view_compute_projection_matrices(
	s_view_camera_fields const *view, box2f const *clip, byte *projection_buffer);

/* Requests resources for clusters (regions of the level) in and just outside the camera view.
   If the physics scratch pool shares the visibility buffer, the search releases that pool
   and any physical overflow pool, then rebuilds only the scratch pool. */
void __fastcall camera_request_visible_resources(transform4x3f const *matrix);

/* Updates wind and animates four fog sheets unless the fog tag is zero or NONE.
   The sheets use the previous view index. Wind uses the current view index or the shared
   index for scaled views. Wind still updates when the sheet range is empty. */
void __fastcall layered_fog_update(void);

/* Updates this view's weather particles and always returns true. In weather_particles.h, s_weather_particle_volume
   supplies state and s_weather_definition supplies wind and fade settings. Without geometry, only time advances.
   Set portal_distance to -1 if the camera's cluster is visible with this weather. Otherwise use the distance
   in world units to the nearest portal plane connecting it directly to a visible cluster with this weather,
   or k_weather_out_of_reach if none connects them. This constant also caps the distance.
   Particles start around the camera and can wrap into a box ahead of it. Removing whole box lengths can change
   camera coordinates without moving the particle or marking it wrapped. Only unwrapped points within 0.2 units
   in those coordinates get a new opacity, proportional to squared distance and reduced by positive portal_distance. */
bool __stdcall weather_particles_update(byte *state, byte const *definition, real portal_distance);

/* Draws this view's particles of positive age and always returns true.
   Pass an s_weather_particle_volume as state_address. Missing geometry draws nothing.
   Type 2 draws lines with separate endpoint opacities. Other types draw textured points. */
bool __stdcall weather_particles_render(void *state_address);

#endif

/* Places split-screen views, builds their cameras and projects the world onto them. The view that results also
   decides which resources to request and where the lens flares, the drifting fog sheets and the weather
   particles appear. The header also declares shared functions for rounding, absolute value, vector length and
   distance tests.
   For a view, start at split_screen_choose_grid, split_screen_place_view and view_camera_from_placement. */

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

/* A position or a size in the grid of split-screen cells. x counts columns and y counts rows. */
struct s_view_grid_point
{
	short x, y;
};

/* Horizontal angle in radians for a camera without a placement. */
extern real g_view_default_horizontal_fov;

/* Queues the lens flares and beams of the visible lights and the lens flares of the sky. Does nothing unless enabled.
   A light must be lit and allowed in this view, and can have a beam without a lens flare. The sky needs a model
   with valid node matrices. Only its first 64 lights count, and flat fog dims their flares. */
void __fastcall lens_flares_submit_for_view(bool enabled);

/* Writes the left, right, bottom and top edges of the view in clip space and always returns true.
   A crop takes precedence over an offset. Either one, or the main menu's map, turns on the detail
   override, which favors more detailed materials and textures. */
bool __fastcall render_camera_get_clip_bounds(s_render_camera_viewport const *view, real *clip_bounds);

/* Builds a view's camera from a placement and sets its clipping distances. Clears the crop and leaves the offsets.
   source is NULL for a camera at the origin with g_view_default_horizontal_fov, converted to a vertical angle for
   a 4 to 3 screen, and a field of view ratio of 1.
   Otherwise the placement's vertical angle and its field of view ratio, the horizontal angle divided by
   g_camera_default_fov, are multiplied by one factor. The view covers cell_extent cells of a grid of grid_size
   cells. The factor is 0.5 if that makes its aspect ratio twice the screen's, compared in whole percent, 0.8 if it
   makes it half and 0.785 for any other shape or if either pointer is NULL. */
void __fastcall view_camera_from_placement(
	s_view_camera_fields *view, s_camera_placement const *source, s_view_grid_point const *cell_extent,
	s_view_grid_point const *grid_size);

/* Rounds up to a whole number. The input's magnitude must be below 2^24. */
long __fastcall real_ceiled_to_long(real value);

/* Returns the absolute value. */
double __cdecl real_absolute_value(real value);

/* Returns the smallest whole number that is not below the input. */
double __stdcall real_ceiling(real value);

/* Returns the largest whole number that is not above the input. */
double __cdecl real_floor(real value);

/* Scales a 2D vector to length one and returns its old length. A vector shorter than 0.0001 stays as it is
   and gives 0. */
real __fastcall normalize2d(point2f *vector);

/* Returns one if the distance between the points is at most the absolute value of radius, else zero. */
long __fastcall points_are_within_distance(point3f const *first_point, point3f const *second_point, real radius);

/* Finds a grid of columns and rows that holds the views and writes its size in cells. layout is an
   e_split_screen_layout (render_frame_views.h). _split_screen_rows puts two views one above the other,
   and any other layout puts them side by side. */
void __fastcall split_screen_choose_grid(long view_count, long layout, s_view_grid_point *grid);

/* Writes the first cell of a view, counted from zero, and the number of cells it covers. dimensions is the size of
   the grid. If the grid has more cells than views, as with three views in two columns and two rows, view zero covers
   two columns with _split_screen_rows and two rows with any other layout. */
void __fastcall split_screen_place_view(
	long view_index, s_view_grid_point const *dimensions, s_view_grid_point *extent, long view_count, long layout,
	s_view_grid_point *cell);

/* Writes the camera transform, its inverse, the edges of the view and the projection to projection_buffer, an
   s_projection_storage. The edges are the left, right, bottom and top limits of the view one unit ahead of the
   camera. clip is the part of the view to show in clip space, or NULL for all of it, from -1 to 1 on both axes.
   A near distance of zero in view selects the camera's own clipping plane. */
void __fastcall view_compute_projection_matrices(
	s_view_camera_fields const *view, box2f const *clip, byte *projection_buffer);

/* Requests resources for the clusters (regions of the level) in and just outside the view of a camera.
   The search uses the buffer of the physics scratch pool. If that pool is open, it is closed for the search together
   with any physical overflow pool, and only the scratch pool is opened again. */
void __fastcall camera_request_visible_resources(transform4x3f const *matrix);

/* Moves the four fog sheets of the current view and its wind. Does nothing if the fog tag is zero or NONE.
   Each player's view has a state of its own, and all scaled views share one more. The wind uses the state of the
   current view, but the sheets use that of the view updated before it. If the far bound of the sheets is not beyond
   the near one, only the wind moves. */
void __fastcall layered_fog_update(void);

/* Moves this view's share of the particles of one volume and always returns true.
   particle_volume is an s_weather_particle_volume and definition the s_weather_definition that holds it
   (weather_particles.h). If the particles cannot be loaded, only the volume's elapsed time advances.
   New particles start around the camera. Live particles can wrap across the box ahead of it. Removing whole box
   lengths alone can leave a particle outside the box. A side of 0.0001 or less disables wrapping.
   Particles that did not wrap turn transparent within 0.2 units of the camera. The distance is taken after whole
   box lengths are removed from the position, and lines and boxes with a side of 0.0001 or less are left out.
   A positive portal_distance makes those near particles fainter still. It is -1 if the camera's own cluster
   appears in the visibility query's cluster list with this weather. Otherwise it is the distance in world units
   to the nearest plane of a portal, an opening between two clusters, that leads from the camera's cluster
   straight to a listed cluster with this weather. The distance is capped at 32767
   (k_weather_out_of_reach in render_lights_shadows_sky.cpp). It is 32767 if no such portal exists. */
bool __stdcall weather_particles_update(byte *particle_volume, byte const *definition, real portal_distance);

/* Draws this view's share of the particles of one volume and always returns true. particle_volume is an
   s_weather_particle_volume. Only particles older than zero seconds are drawn, and none if they cannot be loaded.
   Volumes of type 2 draw lines with an opacity for each end, and others draw textured points.
   Shader setup always returns true. Drawing proceeds without testing its result. */
bool __stdcall weather_particles_render(void *particle_volume);

#endif

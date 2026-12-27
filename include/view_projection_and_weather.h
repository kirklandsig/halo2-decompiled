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

/* Queues the visible lights' lens flares and beams and the sky's lens flares, if enabled is set. */
void __fastcall lens_flares_submit_for_view(bool enabled);

/* Writes the left, right, bottom and top edges of the view in clip space and always returns true.
   A crop takes precedence over an offset. Either one, or a main menu scene, enables the detail
   override, which favors more detailed materials and textures. */
bool __fastcall render_camera_get_clip_bounds(s_render_camera_viewport const *view, real *clip_bounds);

/* Builds a camera from a placement and sets its near and far clipping distances.
   Multiplies the placement's vertical field of view and field of view ratio by 0.785.
   The ratio is the horizontal field of view divided by the default angle.
   With both grid arguments, the factor is 0.5 for twice the screen aspect ratio or 0.8 for half.
   Without a placement, uses the origin, the default horizontal field of view converted to a vertical
   angle and a scale of 1. Clears the crop and leaves the offset settings alone. */
void __fastcall view_camera_from_placement(
	s_view_camera_fields *view, s_camera_placement const *source, s_view_grid_point const *cell_extent,
	s_view_grid_point const *grid_size);

/* Rounds sizes below 2^24 up to a whole number. */
long __fastcall real_ceiled_to_long(real value);

/* Returns the absolute value. real_ceiling returns the smallest whole number at least as large as the input.
   real_floor returns the largest whole number no greater than the input. */
double __cdecl real_absolute_value(real value);
double __stdcall real_ceiling(real value);
double __cdecl real_floor(real value);

/* Scales a 2D vector to length one and returns its old length. A vector shorter than 0.0001 stays as it is
   and gives 0. */
real __fastcall normalize2d(point2f *vector);

/* Returns one if two points are no farther apart than a radius, else zero. */
long __fastcall points_are_within_distance(point3f const *first_point, point3f const *second_point, real radius);

/* Finds a grid of columns and rows that holds the views and writes its width and height in cells. For two views, the
   standard layout (1) stacks them.
   Other layouts put them side by side. */
void __fastcall split_screen_choose_grid(long view_count, long layout, s_view_grid_point *grid);

/* Writes the starting cell and extent for a zero-based view index. With three players, view zero
   spans two columns in the standard layout or two rows in the other layouts. */
void __fastcall split_screen_place_view(
	long view_index, s_view_grid_point const *dimensions, s_view_grid_point *extent, long view_count, long layout,
	s_view_grid_point *cell);

/* Writes the camera transform, its inverse, the edges of the view and the projection into s_projection_storage.
   The edges give the left, right, bottom and top limits of the view one unit ahead of the camera.
   NULL clip uses the full rectangle. A zero near distance selects the camera's own clipping plane. */
void __fastcall view_compute_projection_matrices(
	s_view_camera_fields const *view, box2f const *clip, byte *projection_buffer);

/* Requests resources for the regions of the level visible from the given camera transform.
   The search includes clusters (regions of the level) just outside the normal view.
   Temporarily releases the physics scratch pool if it shares the visibility buffer. */
void __fastcall camera_request_visible_resources(transform4x3f const *matrix);

/* Animates four fog sheets for the current camera and updates the wind.
   The sheets use the state at the previous view index. The wind uses the current view index.
   Skips a fog tag of zero or NONE. */
void __fastcall layered_fog_update(void);

/* Updates this player's share of the weather particles in a box ahead of the camera and always returns true.
   state points to an s_weather_particle_volume. definition points to the s_weather_definition
   that supplies its wind and portal fade distance. Both records are in weather_particles.h.
   If the geometry is unavailable, only elapsed time advances.
   portal_distance is the distance in world units to the nearest portal plane that leads straight from the camera's
   cluster to a visible cluster with this weather. It is -1 if the camera's cluster has this weather itself.
   It is k_weather_out_of_reach (render_lights_shadows_sky.cpp) if no such portal connects the clusters.
   For points that the update does not mark as wrapped, the fade uses the distance from the camera
   after removing whole box widths and heights from the camera-space coordinates. This can leave
   the world position unchanged. Points fade as that distance falls below 0.2 units.
   A positive portal distance reduces their opacity further. */
bool __stdcall weather_particles_update(byte *state, byte const *definition, real portal_distance);

/* Draws particles of positive age and always returns true. Unavailable geometry draws nothing.
   The shader setup always returns true. Its result does not control whether drawing proceeds.
   Particles appear as textured points or, for type 2, as lines with opacity at each end. */
bool __stdcall weather_particles_render(void *state_address);

#endif

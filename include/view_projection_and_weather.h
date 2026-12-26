/* The camera of a view: its field of view, its clip rectangle and its projection, and the place of each
   view on a split screen. */

#ifndef VIEW_PROJECTION_AND_WEATHER_H
#define VIEW_PROJECTION_AND_WEATHER_H

#include "base_definitions.h"

struct s_render_camera_viewport;
struct s_view_camera_fields;
struct s_camera_placement;
struct s_view_grid_size;
struct point2f;
union point3f;
struct s_grid_pair;
struct box2f;
struct transform4x3f;

/* Adds the lens flares of the visible lights and of the sky to the view, if world effects are on. */
void __fastcall lens_flares_submit_for_view(bool enabled);

/* Returns true and writes left, right, bottom and top in clip space. */
bool __fastcall render_camera_get_clip_bounds(s_render_camera_viewport const *view, real *clip_bounds);

/* Builds a camera from a placement, defaulting to the origin if none is supplied. cell_extent gives the
   cells covered within grid_size. */
void __fastcall view_camera_from_placement(
	s_view_camera_fields *view, s_camera_placement const *source, s_view_grid_size const *cell_extent,
	s_view_grid_size const *grid_size);

/* Rounds a real up to a whole number, from its bits. */
long __fastcall real_ceiled_to_long(real value);

double __cdecl real_absolute_value(real value);
double __stdcall real_ceiling(real value);
double __cdecl real_floor(real value);

/* Scales a 2D vector to length one and returns its old length. A vector shorter than 0.0001 stays as it is
   and gives 0. */
real __fastcall normalize2d(point2f *vector);

/* Returns one if two points are no farther apart than a radius, else zero. */
long __fastcall points_are_within_distance(point3f const *first_point, point3f const *second_point, real radius);

/* Finds the smallest grid of columns (x) and rows (y) that holds a number of views. */
void __fastcall split_screen_choose_grid(long view_count, long layout, s_grid_pair *grid);

/* Finds the grid cell of a view and the number of cells it covers. */
void __fastcall split_screen_place_view(
	long view_index, s_grid_pair const *dimensions, s_grid_pair *extent, long view_count, long layout,
	s_grid_pair *cell);

/* Builds the view transform, its inverse, the frustum edges and the projection matrix of a camera. */
void __fastcall view_compute_projection_matrices(
	s_view_camera_fields const *view, box2f const *clip, byte *projection_buffer);

/* Requests resources for clusters visible from the given camera. */
void __fastcall camera_request_visible_resources(transform4x3f const *matrix);

/* Moves four fog sheets and sets their animation, weights and texture coordinates for full screen passes. */
void __fastcall layered_fog_update(void);

/* Moves particles in a box ahead of the camera and wraps them at its edges. */
bool __stdcall weather_particles_update(byte *state, byte const *definition, real portal_distance);

/* Draws the weather particles of the current view as points with a bitmap or, for type 2, as lines. A line
   runs from a place back along the particle's path to the particle, with an opacity for each end. */
bool __stdcall weather_particles_render(void *state_address);

extern real g_view_default_horizontal_fov;

#endif

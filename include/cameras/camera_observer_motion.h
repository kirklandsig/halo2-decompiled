/* The observer blends each local view and keeps the camera clear of walls. A view moves in channels, such as
   position or distance (e_camera_channel in camera_command.h). Each channel follows a curve over the time left
   for its blend. camera_observer_advance in resource_requests.cpp fits the curves and calls
   camera_observer_get_state_difference and the three camera_observer_step functions.
   The header also has the search for the clusters (regions of the level) that a camera sees through portals
   (the flat openings between two clusters). */

#ifndef CAMERA_OBSERVER_MOTION_H
#define CAMERA_OBSERVER_MOTION_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "object_queries.h"
#include "camera_command.h"

struct s_visible_cluster_collection;
struct s_planar_camera;
struct box2f;

/* The observer's view for one local camera. This is the start of s_camera_observer_view in globals.h. */
struct s_view_setup
{
	point3f position;
	s_location location;
	vector3f velocity; /* World units per second. */
	vector3f forward;
	vector3f up;
	real field_of_view; /* Horizontal angle. Both view angles are in radians. */
	real aspect; /* Width divided by height. */
	real screen_shift_x; /* Both shifts are fractions of half the view height. */
	real screen_shift_y;
	real deviation; /* how far the shift moves the point one unit ahead of the camera */
	real vertical_field_of_view;
	real field_of_view_ratio; /* Field of view divided by the default angle. */
};
CHECK_SIZE(s_view_setup, 0x54);
CHECK_OFFSET(s_view_setup, forward, 0x20);

/* The number of values in the curves of all channels: ten for position, offset, screen shift, distance and
   field of view, and three for the rotation vector of the orientation. */
enum { k_camera_curve_value_count = 13 };

/* Number of curve values per channel. Orientation uses a rotation vector in place of two axes. */
extern short g_camera_observer_curve_stride_table[k_camera_channel_count];

/* The x and y bounds of the empty 3D box, used to start a portal's screen rectangle. */
extern box2f *g_real_math_empty_bounds2d;

/* Computes the acceleration of each camera channel. A channel that would accelerate too hard ends its
   blend at once, together with the channels that have the same time left. */
void __fastcall camera_observer_step_acceleration(long user_index);

/* Computes the velocity of each camera channel. It is stored as the derivative with respect to time left,
   so its sign is opposite to velocity. */
void __fastcall camera_observer_step_velocity(long user_index);

/* Computes the change from the current camera state to the target state.
   Each state holds 16 reals in channel order, from position through forward and up.
   Writes 13 reals, ten target-minus-current differences followed by the rotation axis
   scaled by the angle in radians. */
void __fastcall camera_observer_get_state_difference(real const *current, real const *target, real *out);

/* Advances each channel along its curve. At the end, takes the commanded value if a view was supplied
   or continues at the stored velocity otherwise. */
void __fastcall camera_observer_step_state(long user_index);

/* True if all three coordinates are finite and in the range -50000 to 50000 inclusive. */
bool __fastcall point3f_is_in_world_bounds(point3f const *point);

/* Repairs an invalid camera command. Leaves a command that sets no view alone.
   Otherwise repairs the axes and velocity and limits position, offset, distance and field of view.
   If the command still fails validation, resets it to the default axes and field of view
   with no view requested. */
void __fastcall camera_command_make_valid(s_observer_command *command);

/* How camera_observer_is_near_point measures the distance from a camera to the point. */
enum e_camera_distance_mode
{
	_camera_distance_unscaled = 0,
	_camera_distance_with_zoom = 1 /* times the field of view ratio, so a zoomed-in camera counts as nearer */
};

/* Tests whether any assigned local camera is strictly inside the radius in world units.
   mode is an e_camera_distance_mode. A structure must be loaded if any local player is assigned. */
bool __fastcall camera_observer_is_near_point(long mode, point3f const *point, real radius);

/* Lists the clusters that may be visible from the starting cluster, up to the collection limits.
   The search uses the level's visibility bits and current door positions. Each listed cluster counts
   one full camera view without clipping it to portal openings. An empty view rectangle leaves the volume
   unwritten. A starting cluster of NONE gives an empty list. */
void __fastcall visibility_find_potential_clusters(
	long cluster_index, s_visible_cluster_collection *collection, s_planar_camera const *camera);

/* Fills a view from a position and axes, with the default field of view and a 4 to 3 screen. */
void __fastcall camera_view_build_from_axes(
	s_view_setup *view, point3f const *position, vector3f const *forward, vector3f const *up);

/* Follows portals from the starting cluster and collects the visible clusters and clipped view volumes
   for each camera. Supply at most k_search_camera_limit cameras. A starting cluster of NONE
   gives an empty list. */
void __stdcall visibility_find_clusters_through_portals(
	long camera_count, s_planar_camera const *cameras, long cluster_index,
	s_visible_cluster_collection *collection);

/* Returns true if an obstruction blocks the camera's path from start to end.
   A hit writes the fraction of the segment clear before impact. A miss leaves fraction unchanged.
   With exclude_fog_planes set, the trace ignores fog planes. */
bool __fastcall camera_trace_obstruction(point3f const *start, point3f const *end, real *fraction, bool exclude_fog_planes);

/* Builds the local player's view from the blended camera channels.
   Limits the channels, applies any object matrix and backs away from the target as far as walls
   allow unless the command ignores them. Predicts nearby resources when the view changes clusters. */
void __stdcall camera_observer_build_view(long user_index);

#endif

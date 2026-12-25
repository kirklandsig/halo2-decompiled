/* How the camera observer moves a local player's view from one camera command to the next, keeps commands
   within their limits and holds the follow camera clear of walls. */

#ifndef CAMERA_OBSERVER_MOTION_H
#define CAMERA_OBSERVER_MOTION_H

#include "base_definitions.h"

union point3f;
struct s_observer_command;
struct s_flag_holder;
struct s_visible_cluster_collection;
struct s_view_setup;
union vector3f;
struct box2f;

/* Computes the acceleration of each camera channel. A channel that would accelerate too hard ends its
   blend at once, together with the channels that have the same time left. */
void __fastcall camera_observer_step_acceleration(long player_index);

/* Stores the derivative with respect to time left, so its sign is opposite to velocity. */
void __fastcall camera_observer_step_velocity(long player_index);

/* Gives the change from the state second to the state first: ten plain differences, then the rotation
   between their orientations as an axis scaled by its angle. */
void __fastcall camera_observer_get_state_difference(real const *second, real const *first, real *out);

/* Advances each channel along its curve. */
void __fastcall camera_observer_step_state(long player_index);

/* Tells whether a point is finite and within the limits of the world. */
bool __fastcall point3f_is_in_world_bounds(point3f const *point);

/* Repairs a camera command by limiting its parts, or resets it if that is not enough. */
void __fastcall camera_command_make_valid(s_observer_command *command);

/* Tells whether an emitter makes no new particles while earlier ones are still alive. */
long __fastcall particle_definition_emits_only_when_empty(s_flag_holder *holder);

/* Tests whether any local camera is strictly inside the radius. */
bool __fastcall camera_observer_is_near_point(long mode, point3f const *point, real radius);

/* Lists all clusters that may be seen from a cluster, by the visibility bits stored with the level, each
   with the whole view volume of the camera. */
void __fastcall visibility_find_potential_clusters(
	long cluster_index, s_visible_cluster_collection *collection, byte const *camera);

/* Fills a view from a position and axes, with the default field of view and a 4 to 3 screen. */
void __fastcall camera_view_build_from_axes(
	s_view_setup *view, point3f const *position, vector3f const *forward, vector3f const *up);

/* Finds the clusters each camera sees through portals and the view volumes they are seen through. */
void __stdcall visibility_find_clusters_through_portals(
	long camera_count, byte *cameras, long cluster_index, s_visible_cluster_collection *collection);

/* Writes the clear fraction on a hit and returns false on a miss. The narrow test skips fog planes when
   the starting point is inside fog. */
bool __fastcall camera_trace_obstruction(point3f const *start, point3f const *end, real *fraction, bool narrow);

/* Builds a local player's view from the camera channels: limits them, follows the matrix that the command
   may attach the camera to, and keeps the view clear of walls unless bit 4 of the flags is set. */
void __stdcall camera_observer_build_view(long user_index);

extern short g_camera_observer_curve_stride_table[6];
extern box2f *g_real_math_empty_bounds2d;

#endif

/* Actors evade, jump, climb, vault and take cover along a path. Vehicles use the waypoints to
   choose a speed and turn, and flying actors can approach a perch.
   Actors also choose an animation mode and request individual animations. */

#ifndef ACTOR_PATH_MANEUVERS_H
#define ACTOR_PATH_MANEUVERS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum e_evasion_direction
{
	_evade_left = 0,
	_evade_right = 1,
	_evade_forward = 2,
	_evade_back = 3,
	_evade_either_side = 4
};

enum
{
	_movement_axis_forward = 0,
	_movement_axis_backward = 1,
	_movement_axis_right = 2,
	_movement_axis_left = 3
};

enum
{
	_path_surface_jump = 1,
	_path_surface_vertical = 2,
	_path_step_ledge = 5,
	_path_step_perch = 6,
	_vertical_exit = 2
};

/* The avoidance search chooses how the actor handles an obstacle. */
enum
{
	_obstacle_jump = 1,
	_obstacle_smash = 2,
	_obstacle_vault = 3,
	_obstacle_leap = 4,
	_obstacle_climb = 5,
	_obstacle_shoot = 6,
	_obstacle_friendly_vehicle = 7
};

/* Each bit allows a marker on an obstacle where the character can start the move.
   The detour search and biped steering both test these groups of marker flags. */
#define k_path_marker_vault_mask 3
#define k_path_marker_leap_mask 0xe0
#define k_path_marker_climb_mask 0x1800

#define k_default_jump_speed 1.5f
#define k_transition_facing_cosine 0.99f

struct s_pathfinding_data;

struct point2f;
struct s_path_trace_result;
union vector3f;
union point3f;
struct s_path_node_position;
struct s_reference;
struct s_actor_move_request;
union vector2f;
struct s_obstacle_list;

/* Test whether the actor can evade in the given direction over the requested distance.
   Flying actors return false. Try the walkable sectors first. If that fails, a positive
   vertical_distance allows a horizontal trace through open space followed by a drop of up
   to that many world units. FLT_MAX skips the downward trace. The optional has_clear_horizontal_trace
   is true only when the fallback finds open space, even if the drop finds no ground. */
bool __fastcall actor_can_evade_along_direction(
	long actor_index, point2f const *direction, real distance, real vertical_distance,
	bool *has_clear_horizontal_trace, s_path_trace_result *trace);

/* Choose an evasion direction relative to heading and return true if the actor can evade.
   _evade_either_side tries a random side at rest or the steering side when moving.
   It tries neither if the moving actor's lateral component has magnitude at most 0.5.
   Only this mode retries on the opposite side. has_clear_horizontal_trace describes the last
   attempt and stays untouched when the actor tries neither side.
   Write the chosen direction to mode on success or NONE on failure. */
bool __fastcall actor_choose_evasion_direction(
	point2f const *heading, long actor_index, real distance, short *mode, real vertical_distance,
	bool *has_clear_horizontal_trace, s_path_trace_result *trace);

/* Consume the saved launch velocity and always return true to allow takeoff.
   On foot, copy the saved velocity to velocity_out. In a vehicle or without a saved
   velocity, leave velocity_out unchanged. The current jump animation does not affect the result. */
bool __fastcall actor_apply_jump_velocity(long actor_index, vector3f *velocity_out, bool preparing_jump_or_rising);

/* Pass the last attempted obstacle to path searches for five seconds. */
void __fastcall actor_remember_transition_object(long actor_index, long object_index);

/* Return whether the unit accepts the animation. Pass NULL or the address of two real
   horizontal facing components cast to long const *. The request copies their bits unchanged.
   Actors in vehicles return false. */
bool __fastcall actor_request_animation(long actor_index, long animation, long const *facing);

/* Return true when the biped should use direction to look for a supporting surface.
   Look backward while climbing or perching, or toward an unexpired perch target while airborne.
   Cover and peek animations can set point and a downward direction but still return false.
   On false, the biped chooses its own direction and can replace the starting point. */
bool __fastcall actor_get_support_probe_direction(long actor_index, point3f *point, vector3f *direction);

/* Return whether the unit accepted a peek from cover. It must be free to act and within squared
   distance 0.5 of point. With face_prop, facing must be within 45 degrees of the horizontal direction to the prop
   (the object the actor tracks). */
bool __fastcall actor_request_cover_pose(
	long actor_index, short cover_mode, s_path_node_position const *point, bool face_prop,
	vector3f const *facing);

/* Return true while the perch target is current and the unit is free to approach it.
   Steer toward the perch and request the pose within half a unit.
   The function can return true before the unit reaches the perch or if it refuses the pose. */
bool __fastcall actor_approach_perch(long actor_index, vector3f *facing, short *movement_axis);

/* Checks whether an actor outside a vehicle can play the named animation. */
bool __fastcall actor_can_play_animation(long actor_index, long name);

/* Return the unit's animation mode. Prefer the mode requested by the behavior.
   Otherwise use the actor's flags, aggressive pursuit and activity.
   A stationary enemy of the player team uses the default stance in place of retreat. */
long __fastcall actor_choose_animation_mode(long actor_index);

/* Return true if the reference names a firing position and write a one-step perch route
   beginning at s_actor_view::has_valid_path. A missing position returns false and leaves
   request untouched. */
bool __fastcall actor_build_direct_perch_path(
	long actor_index, s_reference reference, s_actor_move_request *request);

/* Return whether the object has reached the current waypoint. Pass its position in point
   and its distance to the waypoint in distance. At intermediate points, test progress along
   the incoming segment only if the outgoing heading is valid. At the last point, use
   the arrival radius or progress along a pass direction. last_out tells whether this is
   the last point. Read direction_out only when direction_valid_out is true. It gives
   the outgoing heading or the final facing.
   A pass direction alone supplies no final facing. A direct move reports a last point
   but never reports arrival here. */
bool __fastcall actor_has_reached_waypoint(
	long actor_index, long object_index, point3f const *point, real distance, bool *last_out,
	bool *direction_valid_out, vector3f *direction_out);

/* Return true if a jump can reach the target. Characters with jump height class 7 or higher
   count as unrestricted and pass this test at any distance. */
bool __fastcall actor_can_jump_to_point(long actor_index, point3f const *origin, point3f const *target);

/* Return true if the solver finds a launch direction and, if the unit is perched, the unit accepts the leap request.
   The solver can give a jump arc or aim straight at the target.
   Normal movement handles low jumps, so success need not queue a launch.
   The lowest set bit among the six height bits in jump_mask selects the initial speed.
   The character's ability limits that speed. With NULL or force, start with the character's own speed. */
bool __fastcall actor_try_jump_to_point(
	long actor_index, signed char const *jump_mask, point3f const *target, bool force);

/* Set the facing and vertical movement for a climb and update the waypoint flag.
   has_reached_waypoint must point to the current flag. A true flag stops the climb.
   An exit request sets it to true even if the unit refuses.
   A perch request leaves the flag unchanged and can still allow movement this tick.
   The facing, axis and movement outputs are optional. */
void __stdcall actor_update_vertical_movement(
	long actor_index, vector3f const *path_direction, vector3f *facing_out, short *movement_axis_out,
	vector3f *movement_out, bool *has_reached_waypoint);

/* Return the speed multiplier for a vehicle or flying unit along the path.
   Multiply the goal and velocity scales by the smallest limit from facing, turning,
   approach and following. ignore_facing skips both facing and velocity adjustments. */
real __fastcall actor_get_path_speed_scale(
	long actor_index, long object_index, point2f const *position, vector2f const *path_direction,
	vector2f const *requested_facing, vector2f const *current_facing, vector2f const *next_direction,
	real waypoint_distance, bool ignore_facing);

/* Return true once the actor turns in place toward a climb or vault marker or attempts
   the move, even if the move fails. If the move fails, the actor can try a jump.
   An unusable marker or one out of reach returns false. */
bool __stdcall actor_try_obstacle_transition(
	long actor_index, short obstacle_action, bool allow_jump, vector3f *direction_out, short *movement_axis_out,
	vector3f *movement_out);

/* Return the steering correction in radians for the destination (type 0) or an intermediate waypoint (type 1).
   The correction is negative if the outgoing direction turns left from the heading to the waypoint.
   The outgoing direction gives the final facing or the heading of the next segment.
   Too little forward clearance gives zero.
   A blocked approach also gives zero when the actor has a starting sector.
   Without one, the function skips the obstacle trace. */
real __fastcall actor_get_turn_adjustment(
	long actor_index, long object_index, short turn_type, point2f const *target, point2f const *origin,
	point2f const *outgoing_direction, s_obstacle_list const *obstacles);

/* Return true if the actor has a clear approach from within 3.5 units of the perch
   and more than 1.2 units in front of it.
   A hit within about 0.3 units of the perch still allows the approach. */
bool __fastcall actor_can_approach_perch_directly(long actor_index, s_reference reference);

#endif

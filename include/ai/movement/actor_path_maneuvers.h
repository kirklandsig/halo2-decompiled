/* Actors evade, jump, climb, vault and take cover along a path. Vehicles use the waypoints to
   choose a speed and turn, and flying actors can approach a perch.
   Actors also choose an animation mode and request individual animations.
   The actor chooses the move. Its unit is the body that carries it out and probes for support. */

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

/* The kind of waypoint at which a vehicle turns, for actor_get_turn_adjustment. */
enum
{
	_turn_at_destination = 0,
	_turn_at_intermediate_point = 1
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

#define k_default_jump_speed 1.5f
#define k_transition_facing_cosine 0.99f

struct point2f;
struct s_path_trace_result;
union vector3f;
union point3f;
struct s_path_node_position;
struct s_reference;
struct s_actor_route_view;
union vector2f;
struct s_obstacle_list;

/* Return true if the actor can evade the requested distance along a horizontal unit direction.
   Flying actors return false. The first test needs trace and succeeds on a clear sector
   trace with a sector index. The fallback leaves trace alone.
   A positive vertical_distance allows a fallback across open space. Any accepted hit
   within that distance below the far end counts. FLT_MAX skips the drop test.
   The optional has_clear_horizontal_trace is true only for a clear fallback crossing,
   even if the drop finds no ground. */
bool __fastcall actor_can_evade_along_direction(
	long actor_index, point2f const *direction, real distance, real vertical_distance,
	bool *has_clear_horizontal_trace, s_path_trace_result *trace);

/* Chooses a dodge relative to heading, a horizontal unit vector, and returns true if the actor can make it.
   evasion_direction holds the requested direction (e_evasion_direction) and receives the chosen direction
   or NONE on failure.
   Only _evade_either_side uses the path vector. It tries the side the vector favors first,
   or a random side at rest, then the other. A moving actor tries neither if the path
   vector projects at most 0.5 units to either side of heading.
   has_clear_horizontal_trace reports the last attempt and stays untouched without one. */
bool __fastcall actor_choose_evasion_direction(
	point2f const *heading, long actor_index, real distance, short *evasion_direction, real vertical_distance,
	bool *has_clear_horizontal_trace, s_path_trace_result *trace);

/* Consume the saved launch velocity and always return true to allow takeoff.
   On foot, copy the saved velocity to velocity_out. In a vehicle or without a saved
   velocity, leave velocity_out unchanged. The function ignores preparing_jump_or_rising, so the
   current jump animation does not affect the result. */
bool __fastcall actor_apply_jump_velocity(long actor_index, vector3f *velocity_out, bool preparing_jump_or_rising);

/* Records the one obstacle that path searches skip when classifying obstacles for a move.
   Another call replaces it and restarts the five-second timer. Removal clears it early. */
void __fastcall actor_remember_transition_object(long actor_index, long object_index);

/* Requests a single animation on foot and returns whether the unit accepts it. Pass NULL or the address of two real
   horizontal facing components cast to long const *. The request copies their bits unchanged.
   Actors in vehicles return false. */
bool __fastcall actor_request_animation(long actor_index, long animation, long const *facing);

/* Returns true when direction tells the biped where to look for a supporting surface.
   Cover and peek always return false, even when animation physics sets point and aims down.
   Other poses aim backward during vertical movement or perching. Otherwise an airborne
   biped needs a current perch target and a direction to it long enough to normalize.
   On false the biped chooses its own direction and can replace the starting point. */
bool __fastcall actor_get_support_probe_direction(long actor_index, point3f *point, vector3f *direction);

/* Request a peek from cover and return true if the unit accepts it. cover_mode is the side of
   the cover, an e_cover_side of firing_position_approaches.h. The unit must be free to act and the actor
   within about 0.7 units of point (squared distance 0.5). With face_prop, the actor needs a current reference to
   a tracked object or swarm (the prop). The horizontal direction to the prop must normalize
   and its dot product with facing must reach cos(45 degrees). This assumes a unit facing. */
bool __fastcall actor_request_cover_pose(
	long actor_index, short cover_mode, s_path_node_position const *point, bool face_prop,
	vector3f const *facing);

/* Steers toward the perch saved before a jump and requests the perch pose once the actor is close.
   Return true while the perch target is current and the unit is free to approach it.
   Set facing and select the forward movement axis only if the direction to the perch can be normalized.
   At less than half a unit the actor requests the pose even if both outputs stayed
   unchanged. Refusal still returns true. */
bool __fastcall actor_approach_perch(long actor_index, vector3f *facing, short *movement_axis);

/* Return true if the actor is on foot and the unit finds the named action or overlay.
   An overlay plays on top of the base action.
   A miss in _animation_mode_after_script also checks the default mode.
   The unit need not be free to play it. */
bool __fastcall actor_can_play_animation(long actor_index, long name);

/* Return the unit's animation mode. Prefer the mode requested by the behavior.
   Otherwise use the actor's flags, aggressive pursuit and activity.
   A stationary enemy of the player team uses the default stance in place of retreat. */
long __fastcall actor_choose_animation_mode(long actor_index);

/* Build a one-step perch route and return true if the firing position exists.
   route is the actor's stored route, (s_actor_route_view *)&actor->has_valid_path. Use g_firing_position_none
   or a valid zone or dynamic set index. A missing position returns false and leaves route untouched. */
bool __fastcall actor_build_direct_perch_path(
	long actor_index, s_reference reference, s_actor_route_view *route);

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

/* Returns true if the character can jump from origin to target at its launch speed, by an arc or a
   straight aim that the solver for thrown and fired objects finds. Characters with jump height
   class 7 or higher count as unrestricted and pass this test at any distance. */
bool __fastcall actor_can_jump_to_point(long actor_index, point3f const *origin, point3f const *target);

/* Tries a jump to target. Returns true if the solver succeeds and any perched unit accepts the leap.
   Low jumps can succeed without queuing a launch. Normal movement handles them.
   A mask requires movement settings. Normally one of its six height bits must be set.
   The lowest set bit selects the initial speed up to the character's class, or zero
   without a class. With force, any nonzero mask or a positive class qualifies.
   NULL or force uses the character's speed. A retry at the minimum speed plus 0.03
   can exceed the initial speed. Mask bit zero suppresses saving a launch velocity
   even with force. */
bool __fastcall actor_try_jump_to_point(
	long actor_index, signed char const *jump_mask, point3f const *target, bool force);

/* Set climb facing and movement. Pass the current waypoint flag and any desired outputs.
   If the actor already reached the waypoint, it skips both pose requests and movement.
   An exit request sets the flag even on refusal. A perch request leaves it unchanged
   and may allow movement. */
void __stdcall actor_update_vertical_movement(
	long actor_index, vector3f const *path_direction, vector3f *facing_out, short *movement_axis_out,
	vector3f *movement_out, bool *has_reached_waypoint);

/* Return the path speed multiplier for a vehicle or flying unit using its vehicle settings.
   The character needs a vehicle settings entry for this object's definition.
   Apply the goal and velocity scales to the smallest facing, turn, approach or following limit.
   NULL next_direction skips the turn limit. ignore_facing skips the facing limit and velocity scale.
   Turns still use current_facing and following still uses relative velocity. */
real __fastcall actor_get_path_speed_scale(
	long actor_index, long object_index, point2f const *position, vector2f const *path_direction,
	vector2f const *requested_facing, vector2f const *current_facing, vector2f const *next_direction,
	real waypoint_distance, bool ignore_facing);

/* Takes the actor over the obstacle in its way by a climb or a vault at a marker, a named place on the
   obstacle's model. Return true if the actor turns in place toward the marker or attempts
   the move, even if the height test or request fails. allow_jump permits a fallback jump.
   Only a turn sets direction_out and movement_axis_out. It also zeros movement_out.
   A target outside forward reach returns false and leaves the outputs alone.
   A missing marker or animation, unsupported action or misaligned approach returns false
   and zeros movement_out. Failed attempts also zero it, even if the fallback jump succeeds.
   An accepted climb or vault leaves the outputs alone. */
bool __stdcall actor_try_obstacle_transition(
	long actor_index, short obstacle_action, bool allow_jump, vector3f *direction_out, short *movement_axis_out,
	vector3f *movement_out);

/* Return the steering correction in radians for a turn at a waypoint. turn_type is _turn_at_destination
   or _turn_at_intermediate_point. Any other value gives zero.
   The character needs vehicle settings for the object. Pass the final facing or next heading.
   outgoing_direction is a horizontal unit vector.
   Left turns give negative corrections. Insufficient clearance or a blocked approach gives zero.
   A starting sector of NONE skips the obstacle trace. */
real __fastcall actor_get_turn_adjustment(
	long actor_index, long object_index, short turn_type, point2f const *target, point2f const *origin,
	point2f const *outgoing_direction, s_obstacle_list const *obstacles);

/* Return true if the body marker has a clear approach to a perch from less than
   3.5 units away and more than 1.2 units ahead along the perch's horizontal facing.
   A hit within about 0.3 units of the perch still allows the approach.
   The same reference rules apply as for actor_build_direct_perch_path. */
bool __fastcall actor_can_approach_perch_directly(long actor_index, s_reference reference);

#endif

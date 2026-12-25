/* The special moves of an actor on and beside its path: picking a direction to evade, jumps, perches,
   cover poses, climbing and vaulting over obstacles, vertical movement and single animations. */

#ifndef ACTOR_PATH_MANEUVERS_H
#define ACTOR_PATH_MANEUVERS_H

#include "base_definitions.h"

struct point2f;
struct s_path_trace_result;
union vector3f;
union point3f;
struct s_path_node_position;
struct s_reference;
struct s_actor_move_request;
union vector2f;
struct s_obstacle_list;

/* Tests a ground actor's escape across sectors, then through open space if vertical_distance is positive. */
bool __fastcall actor_can_evade_along_direction(
	long actor_index, point2f const *direction, real distance, real vertical_distance, bool *vertical_out,
	s_path_trace_result *trace);

/* Modes 0 through 3 test left, right, forward and back relative to heading. */
bool __fastcall actor_choose_evasion_direction(
	point2f const *heading, long actor_index, real distance, short *mode, real vertical_distance,
	bool *vertical_out, s_path_trace_result *trace);

/* Writes the velocity of the jump the actor has pending to facing, unless the actor is in a vehicle, and
   clears the jump. The last argument is not used. */
bool __fastcall actor_apply_jump_velocity(long actor_index, vector3f *velocity_out, bool unused);

/* Remembers for five seconds the object at which the actor made or tried a special move; the path settings
   pass it on to the path searches. */
void __fastcall actor_remember_transition_object(long actor_index, long value);

/* Asks the actor's unit, unless it is in a vehicle, to play an animation impulse (request 0x19), facing
   along the planar direction target if there is one. */
bool __fastcall actor_request_animation(long actor_index, long animation, long const *target);

/* Probe backward during vertical movement or perching, or toward an unexpired perch while airborne. */
bool __fastcall actor_get_support_probe_direction(long actor_index, point3f *point, vector3f *direction);

/* Asks the actor's unit to peek from cover at a point (request 0x25) once the squared distance to it is at
   most 0.5. */
bool __fastcall actor_request_cover_pose(
	long actor_index, short unknown, s_path_node_position const *point, bool face_prop,
	vector3f const *facing);

/* Returns true while the perch target is current and the unit can start an action. */
bool __fastcall actor_approach_perch(long actor_index, vector3f *facing, short *unknown);

/* Checks whether an actor outside a vehicle can play the named animation. */
bool __fastcall actor_can_play_animation(long actor_index, long name);

/* Chooses the animation mode of the unit: the one the behavior asks for, else one that follows from its
   flags, an aggressive pursuit or the activity mode of the actor. */
long __fastcall actor_choose_animation_mode(long actor_index);

/* Writes a path of one step (type 6) straight from the actor to a perch, without a search. Returns false
   when the reference names no position. */
bool __fastcall actor_build_direct_perch_path(
	long actor_index, s_reference reference, s_actor_move_request *request);

/* Direct movement reports a last point that is never reached here. */
bool __fastcall actor_has_reached_waypoint(
	long actor_index, long object_index, point3f const *point, real distance, bool *last_out,
	bool *direction_valid_out, vector3f *direction_out);

/* Tests whether a jump can reach the target, accepting any distance for unrestricted jumpers. */
bool __fastcall actor_can_jump_to_point(long actor_index, point3f const *origin, point3f const *target);

/* Chooses a launch speed and tries to launch the actor at the target. types has a bit for each of the six
   jump heights the link in the path calls for: the lowest one decides the speed, up to what the
   character can do. */
bool __fastcall actor_try_jump_to_point(
	long actor_index, signed char const *types, point3f const *target, bool force);

/* Moves a unit that is in vertical movement (physics mode 5) up or down along its path, facing the surface
   it is on. */
void __stdcall actor_update_vertical_movement(
	long actor_index, vector3f const *input, vector3f *facing_out, short *type_out, vector3f *movement_out,
	bool *has_reached_waypoint);

/* Multiplies the goal and velocity scales by the smallest limit from facing, turning, approach and
   following. ignore_facing skips both facing and velocity adjustments. */
real __fastcall actor_get_path_speed_scale(
	long actor_index, long object_index, point2f const *position, vector2f const *path_direction,
	vector2f const *facing, vector2f const *desired, vector2f const *next_direction, real distance,
	bool ignore_facing);

/* Turns toward a nearby marker to climb (5) or vault (3), then tries the move and optionally a jump. */
bool __stdcall actor_try_obstacle_transition(
	long actor_index, short type, bool allow_jump, vector3f *direction_out, short *type_out,
	vector3f *movement_out);

/* Returns the steering adjustment in radians for leaving the last waypoint (type 0) or an earlier one
   (type 1) along facing. */
real __fastcall actor_get_turn_adjustment(
	long actor_index, long object_index, short type, point2f const *target, point2f const *origin,
	point2f const *facing, s_obstacle_list const *obstacles);

/* Checks whether the actor can go straight to a perch: it is within 3.5 of the perch, more than 1.2 in
   front of it, and nothing is in between, or only something within about 0.3 of the perch. */
bool __fastcall actor_can_approach_perch_directly(long actor_index, s_reference reference);

#endif

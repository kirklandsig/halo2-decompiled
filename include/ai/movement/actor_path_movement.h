/* This header describes the actor data and operations for following a route one waypoint at a time.
   It also holds the types of movement goal and the functions that clear a goal and record an arrival.
   Start at actor_update_path_following.
   s_actor_moving is a view of s_actor_view. Its path array starts at the point inside each
   route entry, so path following can step directly between points.
   A move along a direction can take the place of the route until its timer expires,
   the actor gets stuck or the actor passes a distance limit. Negative ticks disable the timer. */

#ifndef ACTOR_PATH_MOVEMENT_H
#define ACTOR_PATH_MOVEMENT_H

#include "base_definitions.h"
#include "actor_datum.h"
#include "real_math_types.h"
#include "globals.h"
#include "path_point_positions.h"
#include "path.h"

/* Values of goal_type. A direct goal uses the flight route test without a sector, even for a ground actor. */
enum
{
	_goal_none = 0,
	_goal_hold_position = 1,
	_goal_point = 2,
	_goal_direct_point = 3,
	_goal_firing_position = 4,
	_goal_direct_firing_position = 5,
	_goal_perch = 6,
	_goal_prop = 7
};

/* Values of route_status. k_route_incomplete means the actor stopped at the last stored point
   of a partial route. k_route_failed means route planning, landing or perching failed. */
enum
{
	k_route_none = 0,
	k_route_following = 1,
	k_route_arrived = 2,
	k_route_failed = 3,
	k_route_incomplete = 4
};

/* Bits of s_character_movement_view::flags. They say whether the character can perch, whether it can fly
   and whether it never crouches. */
enum
{
	k_movement_perch_flag = 0x10,
	k_movement_flight_flag = 0x20,
	k_movement_no_crouch_flag = 0x40
};

/* Each node starts at the point in s_actor_point_entry. The bytes after it belong to
   the next entry or, after the last node, to the obstacle and saved link fields. */
struct s_actor_path_point
{
	s_path_node_position node;
	byte unknown10[0x1c - 0x10];
};

/* Path following steps between the points inside s_actor_view::path_entries.
   The firing state is the upper half of s_actor_view::weapon_status_flags. */
struct s_actor_moving
{
	byte unknown000[0x7];
	bool is_swarm;
	byte unknown008[0x18 - 0x8];
	long unit_index;
	byte unknown01c[0x40 - 0x1c];
	bool can_update_path;
	byte unknown041[0x54 - 0x41];
	long character_index; /* Character tag. */
	byte unknown058[0x86 - 0x58];
	short alert_state;
	byte unknown088[0x227 - 0x88];
	bool has_reached_firing_position;
	byte blind_flag;
	bool is_flying;
	byte unknown22a[0x22c - 0x22a];
	point3f head_position;
	point3f position;
	byte unknown244[0x264 - 0x244];
	bool is_airborne;
	byte submerged_flag;
	bool is_driver;
	byte is_passenger;
	bool is_gunner;
	byte unknown269[0x26c - 0x269];
	long vehicle_index; /* NONE when moving on foot. */
	byte unknown270[0x274 - 0x270];
	long weapon_holder_index;
	byte unknown278[0x27c - 0x278];
	s_path_node_position path_location;
	long sector_index;
	vector3f forward;
	byte unknown29c[0x300 - 0x29c];
	long transition_object_index; /* Last attempted obstacle, or NONE. */
	short transition_memory_ticks;
	byte unknown306[0x328 - 0x306];
	short threat_level;
	byte unknown32a[0x338 - 0x32a];
	long current_target_prop_ref_index; /* Combat target chosen by threat assessment, or NONE. */
	byte unknown33c[0x350 - 0x33c];
	long lost_contact_ticks;
	byte unknown354[0x3e4 - 0x354];
	byte can_cross_broken_surfaces;
	byte unknown3e5[0x484 - 0x3e5];
	bool allows_idle_animation;
	bool allows_moving_idle_animation;
	byte unknown486[0x48b - 0x486];
	bool is_fire_forced;
	byte unknown48c[0x4ac - 0x48c];
	short goal_type;
	bool can_pass_through;
	byte unknown4af[0x4b8 - 0x4af];
	union
	{
		s_path_node_position goal_target;
		s_reference firing_position_reference;
	};
	byte unknown4c8[0x4cc - 0x4c8];
	real arrival_radius_override; /* Zero selects the usual radius. */
	byte unknown4d0[0x4e8 - 0x4d0];
	bool is_cover_goal;
	byte unknown4e9[0x4ec - 0x4e9];
	s_path_node_position destination;
	byte unknown4fc[0x504 - 0x4fc];
	short route_status; /* k_route_none through k_route_incomplete. */
	bool has_attempted_path_search;
	byte unknown507[0x50c - 0x507];
	bool has_valid_path;
	byte unknown50d[0x528 - 0x50d];
	s_path_node_position path_start;
	bool is_path_complete; /* The stored route needs no more steps. It can end short of the goal within its radius. */
	char path_count;
	char path_index;
	byte unknown53b[0x548 - 0x53b];
	s_actor_path_point path[k_actor_path_step_count];
	byte unknown5b8[0x5d0 - 0x5b8];
	bool is_moving;
	byte movement_aiming_flag;
	bool has_reached_waypoint;
	byte unknown5d3[0x5d8 - 0x5d3];
	bool is_stuck;
	byte unknown5d9[0x5ec - 0x5d9];
	/* World offset to the waypoint. Direct movement supplies its own vector,
	   which is the plane normal for a timed move. */
	vector3f path_direction;
	byte unknown5f8[0x605 - 0x5f8];
	bool has_movement_override;
	byte unknown606[0x608 - 0x606];
	plane3f movement_plane;
	real movement_distance_limit;
	short movement_override_ticks; /* Negative for a move without a time limit. */
	short movement_pause_ticks;
	byte unknown620[0x622 - 0x620];
	bool has_jump_velocity;
	byte unknown623;
	real jump_direction_x;
	real jump_direction_y;
	real launch_horizontal_speed; /* Launch speeds are in world units per second. */
	real launch_vertical_speed;
	long perch_expiration_time; /* Game tick, or NONE once the unit accepts the perch. */
	s_path_node_position perch_target;
	vector3f perch_normal;
	s_actor_vehicle_turn vehicle_turn; /* Shares steering history with flight and strafing in s_actor_view. */
	byte unknown67c[0x6c0 - 0x67c];
	bool can_play_idle_animation; /* Result of the last idle check, including temporary restrictions. */
	byte unknown6c1[0x6d1 - 0x6c1];
	bool can_turn_freely;
	byte unknown6d2[0x6fe - 0x6d2];
	short firing_state;
	short firing_state_ticks;
	byte unknown702[0x722 - 0x702];
	short target_type;
	long target_prop_ref_index; /* Firing target when target_type is k_actor_target_prop. */
	byte unknown728[0x858 - 0x728];
	long first_command_script_index;
	byte unknown85c[0x888 - 0x85c];
};

CHECK_SIZE(s_actor_moving, sizeof(s_actor_view));
CHECK_OFFSET(s_actor_moving, character_index, 0x54);
CHECK_OFFSET(s_actor_moving, head_position, offsetof(s_actor_view, head_position));
CHECK_OFFSET(s_actor_moving, path_direction, 0x5ec);
CHECK_OFFSET(s_actor_moving, launch_horizontal_speed, offsetof(s_actor_view, launch_horizontal_speed));
CHECK_OFFSET(s_actor_moving, launch_vertical_speed, offsetof(s_actor_view, launch_vertical_speed));
CHECK_OFFSET(s_actor_moving, vehicle_turn, 0x654);
CHECK_OFFSET(s_actor_moving, can_play_idle_animation, offsetof(s_actor_view, can_play_idle_animation));

/* The arrival test reads the unit or vehicle through its object header. */
struct s_moving_object
{
	long tag_index;
	byte unknown004[0x88 - 0x4];
	vector3f velocity;
};

/* Returns the movement fields of the actor at this index. */
inline s_actor_moving *actor_moving_get(long actor_index)
{
	return (s_actor_moving *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_moving));
}

/* Returns the object from its pool header without checking that the slot is in use. */
inline s_moving_object *moving_object_get(long object_index)
{
	return (s_moving_object *)((s_object_header_view *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
}

/* Return the usual arrival radius. This is the goal override or the vehicle or character radius,
   with a minimum of 0.2 units. Pass-through goals have separate arrival rules. */
real actor_get_arrival_radius(long actor_index);

/* Start moving toward the current waypoint, measuring from the vehicle or unit in flight. */
void actor_path_update_direction(long actor_index);

/* Advance to the next stored waypoint and return true if there is one.
   At the last point, stop and record arrival or mark the route incomplete. */
bool actor_path_advance(long actor_index);

/* Update the actor's direction toward the current waypoint each tick.
   First replan a following or failed route when due, then check for arrival.
   If the actor no longer follows a valid route, stop it and mark the path as invalid. */
void actor_update_path_following(long actor_index);

/* Return true if the actor reaches its destination.
   Normally the actor must be inside the arrival radius. For a pass-through goal
   without a vehicle, the actor must be on the final segment and past the plane
   through the destination perpendicular to that segment. The radius does not matter.
   For a pass-through goal in a vehicle, add half a unit to the radius when the
   unit is moving away from the destination. */
bool actor_has_reached_destination(long actor_index, real radius);

/* Record arrival and return true if the actor reaches its destination or runs out of steps
   on a route it follows. Return true even if a request to land or perch marks the route as failed. */
bool actor_path_finish_on_arrival(long actor_index);

/* Start a move along direction and always return true.
   The move ends when the signed distance from the plane through point across the direction exceeds distance,
   the timer expires or the actor gets stuck. Negative ticks disable the timer. */
bool actor_start_directional_move(
	long actor_index, point3f const *point, vector3f const *direction, real distance, short ticks);

/* Return true and write the direction while the move is active.
   Count down one tick if the timer is positive. Return false for an absent or finished move. */
bool actor_get_movement_override(long actor_index, vector3f *direction);

/* Return true if the actor has a valid path and its route status is k_route_following.
   A paused actor can still be following its path. */
bool actor_is_following_path(long actor_index);

/* Clear the goal and mark the path as invalid. Also clear the route status, blocking object and
   saved link exclusions. */
void actor_reset_movement_goal(long actor_index);

/* Mark the route as arrived. Set has_reached_firing_position for a cover goal or when the actor
   is within the arrival radius plus 0.2 units of its firing position in the squad's areas.
   If allowed, ask a flying biped to land or perch where appropriate. Acceptance also sets the flag.
   A missing target or rejected request changes arrival to failure. */
void actor_on_path_arrival(long actor_index, bool allow_flight_landing);

#endif

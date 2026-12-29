/* Drivers choose between forward and reverse arcs on the left and right turning circles. */

#ifndef ACTOR_VEHICLE_TURNS_H
#define ACTOR_VEHICLE_TURNS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_first_steering_pass = 0
};

/* Throttle correction for vehicle settings without a positive full_throttle_speed, in turns and during forward
   travel in actor_vehicle_strafing.cpp. The gain scales the response to the difference between the requested and the
   measured speed. */
#define k_default_throttle_correction_gain 4.02f
#define k_default_full_throttle_speed 6.0f

/* The driver scores candidate arcs and keeps the chosen turn in the actor.
   exit_direction is the planned final facing. A clearance test can shorten the arc without changing it.
   For tangent turns, ends_moving_away compares the final travel direction with the direction
   to the waypoint from the start of the turn. Quarter turns always leave it false. */
struct s_actor_vehicle_turn
{
	byte uses_left_circle;
	bool ends_moving_away;
	byte unknown02[2];
	real arc_angle; /* Radians remaining, negative in reverse. */
	real score;
	point2f exit_direction;
	real previous_heading; /* Radians at the last steering update. */
	short candidate_index;
	byte unknown1a[2];
	real arc_throttle; /* Forward demand before the vehicle limit, with negative demand stored as zero. */
	real previous_arc_throttle; /* Saved on the first steering pass. */
	byte has_previous_turn;
	byte unknown25[3];
};

CHECK_OFFSET(s_actor_vehicle_turn, candidate_index, 0x18);
CHECK_OFFSET(s_actor_vehicle_turn, has_previous_turn, 0x24);
CHECK_SIZE(s_actor_vehicle_turn, 0x28);

struct s_character_vehicle_entry;
union point3f;
union vector3f;
struct s_obstacle_list;

/* Return true if the vehicle's center and at least one of its sides clear the turn and no tested
   obstacle overlaps it. Each side trace starts up to the clearance radius from the center.
   Without a starting sector, return true without testing the turn.
   Trace the center and both edges in steps of at most 45 degrees. Each blocked edge costs 20%
   of the score, even when the turn passes. A blocked center or two blocked edges stop the arc
   at the blocked step and return false. An overlap with an obstacle on the optional list lowers
   the score and returns false. Ignore bipeds controlled by hostile actors. */
bool __fastcall actor_vehicle_is_turn_clear(
	long actor_index, s_actor_vehicle_turn *turn, s_character_vehicle_entry const *settings,
	point3f const *position, vector3f const *facing, vector3f const *left, real turn_radius,
	s_obstacle_list const *obstacle_list);

/* Choose an arc for the waypoint and calculate facing and throttle.
   Test the highest scoring arc first. Accept it if it counts as clear.
   A blocked arc can still win if it ranks first again after the clearance penalty.
   Between path updates, keep the turn until the vehicle nearly faces or passes its exit.
   The pass argument counts the steering passes within one tick. The first, number zero, saves
   the previous throttle. Throttle ranges from -1 to 1.
   Reverse arcs request full reverse speed. Speed correction can also give a forward arc
   negative throttle when the vehicle travels too fast.
   With no positive score, set is_blocked and leave facing and throttle unchanged.
   Arrival sets reached_waypoint and leaves the other outputs unchanged.
   If the actor is not moving, has already reached the waypoint or lacks vehicle settings,
   clear the saved turn and forward throttle without writing any outputs. */
void __fastcall actor_vehicle_steer_by_arc(
	long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, real *throttle_out, bool *is_blocked, bool *reached_waypoint,
	short pass);

#endif

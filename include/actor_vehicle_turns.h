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

#define k_turn_two_pi 6.2831854820251465f
#define k_turn_default_gain 4.019999980926514f
#define k_turn_default_full_throttle_speed 6.0f

/* The driver scores candidate arcs and keeps the chosen turn in the actor.
   exit_direction is the facing at the end.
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
	real arc_throttle; /* Forward demand before the vehicle limit, zero in reverse. */
	real previous_arc_throttle; /* Saved on the first steering pass. */
	byte has_previous_turn;
	byte unknown25[3];
};

CHECK_OFFSET(s_actor_vehicle_turn, candidate_index, 0x18);
CHECK_OFFSET(s_actor_vehicle_turn, has_previous_turn, 0x24);
CHECK_SIZE(s_actor_vehicle_turn, 0x28);

struct s_tag_element;
union point3f;
union vector3f;
struct s_obstacle_list;

/* Trace the center and both edges in steps of at most 45 degrees. A blocked edge costs score.
   A blocked center or two blocked edges shorten the arc and return false. An obstacle overlap also
   lowers the score and returns false. Without a starting sector the turn counts as clear. */
bool __fastcall actor_vehicle_is_turn_clear(
	long actor_index, s_actor_vehicle_turn *turn, s_tag_element const *settings,
	point3f const *position, vector3f const *facing, vector3f const *left, real turn_radius,
	s_obstacle_list const *obstacle_list);

/* Choose the highest scoring arc. A blocked arc can still win after the clearance penalty.
   Between path updates, keep the turn until the vehicle nearly faces or passes its exit.
   Pass zero saves the previous throttle. Negative throttle drives in reverse. */
void __fastcall actor_vehicle_steer_by_arc(
	long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, real *throttle_out, bool *is_blocked_out, bool *reached_waypoint,
	short pass);

#endif

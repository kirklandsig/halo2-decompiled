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

/* arc_angle is in radians and is negative in reverse. exit_direction is the facing at the end.
   For tangent turns, ends_moving_away compares the final travel direction with the direction
   to the waypoint from the start of the turn. Quarter turns always leave it false. */
struct s_actor_vehicle_turn
{
	byte uses_left_circle;
	bool ends_moving_away;
	byte unknown02[2];
	real arc_angle;
	real score;
	point2f exit_direction;
	real previous_heading;
	short candidate_index;
	byte unknown1a[2];
	real arc_throttle;
	real previous_arc_throttle;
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

/* Traces up to 45 degrees per step. */
bool __fastcall actor_vehicle_is_turn_clear(
	long actor_index, s_actor_vehicle_turn *turn, s_tag_element const *settings,
	point3f const *position, vector3f const *facing, vector3f const *left, real turn_radius,
	s_obstacle_list const *obstacle_list);

/* When path updates are disabled, keep the turn until the vehicle nearly faces or passes its exit. */
void __fastcall actor_vehicle_steer_by_arc(
	long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, real *throttle_out, bool *is_blocked_out, bool *reached_waypoint,
	short pass);

#endif

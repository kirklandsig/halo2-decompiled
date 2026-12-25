/* Drivers choose between forward and reverse arcs on the left and right turning circles. */

#ifndef ACTOR_VEHICLE_TURNS_H
#define ACTOR_VEHICLE_TURNS_H

#include "base_definitions.h"

struct s_actor_vehicle_turn;
struct s_actor_vehicle_turn_settings;
union point3f;
union vector3f;
struct s_vehicle_turn_obstacles;

/* Traces up to 45 degrees per step. */
bool __fastcall actor_vehicle_is_turn_clear(
	long actor_index, s_actor_vehicle_turn *turn, s_actor_vehicle_turn_settings const *settings,
	point3f const *position, vector3f const *facing, vector3f const *left, real turn_radius,
	s_vehicle_turn_obstacles const *obstacle_list);

/* When path updates are disabled, keep the turn until the vehicle nearly faces or passes its exit. */
void __fastcall actor_vehicle_steer_by_arc(
	long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, real *throttle_out, bool *is_blocked_out, bool *reached_waypoint,
	short pass);

#endif

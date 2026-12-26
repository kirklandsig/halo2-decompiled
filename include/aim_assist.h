/* Aim assistance ranks targets for a player's view and shot. */

#ifndef AIM_ASSIST_H
#define AIM_ASSIST_H

#include "base_definitions.h"
#include "slot_handler.h"

/* Flags 8 and 0x10 mark tracking modes 1 and 2, and 0x20 marks a weapon ready to track in mode 1. */
struct s_aim_assist_weapon_limits
{
	real primary_angle;
	real primary_range;
	real scaled_angle;
	real scaled_range;
	real outer_angle;
	dword flags;
	real secondary_angle;
	real secondary_range;
	real maximum_distance;
};

CHECK_OFFSET(s_aim_assist_weapon_limits, flags, 0x14);

struct s_aim_target;
struct s_unit_state_tail;

/* Chooses the aim target of a local player in a first person or following view. turn_rates gets the yaw
   and pitch rates, in radians per second, that keep the view on the moving target, and in k how
   strongly to apply them. Start with no target and zero rates. A target can affect the turn rates
   even if both weapon scores are zero and no object is returned. Mouse aiming sets k to zero. */
void __stdcall player_find_aim_target(long user_index, s_aim_target *aim_target, vector3f *turn_rates);

/* marker_target must point to the unit's full aim_target, including its point, flags and scores.
   Blend the direction from the shot origin (point) to the view ray's hit (128-unit trace) toward the target using the
   primary or secondary weapon score. Return true for full strength without seat cone clipping.
   In distributed play a stored target point sets the direction directly and returns true.
   A false result can still change direction. */
bool __fastcall player_adjust_shot_direction(
	long player_index, s_unit_state_tail const *marker_target, bool primary, point3f *point, vector3f *direction);

/* Returns the product of two weights, one for angle in radians and one for distance in world units.
   Each stays at 1 through half its positive limit, falls linearly to 0 at the limit and stays 0 beyond it.
   A zero limit gives zero weight even at zero angle or distance. */
real __fastcall aim_assist_get_falloff(real angle, real maximum_angle, real distance, real maximum_distance);

#endif

/* Aim assistance ranks targets for a player's view and shot. */

#ifndef AIM_ASSIST_H
#define AIM_ASSIST_H

#include "base_definitions.h"
#include "slot_handler.h"

/* These limits govern shot assistance, turning the view and weapon tracking.
   The primary and secondary pairs each weight how far that weapon's shot bends
   toward a target. Zoom narrows the primary angle and extends its range. The secondary
   pair stays unzoomed. Turning uses the larger zoom-adjusted angle and range from
   the two weapons in scaled_angle and scaled_range. The outer angle limits a seated player's shot.
   Each weapon contributes the larger of its outer angle and shot angle, adjusted for zoom.
   Both weapons use the larger of these limits.
   A target with zero tracking range uses default_tracking_range for lock-on and homing.
   Flag 8 marks active lock-on (mode 1). Flag 0x10 marks active homing (mode 2).
   Flag 0x20 marks a weapon ready to lock on. */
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
	real default_tracking_range;
};

CHECK_OFFSET(s_aim_assist_weapon_limits, flags, 0x14);

struct s_aim_target;
struct s_unit_aim_target;

/* Chooses the aim target of a local player in a first person or following view.
   The function first clears the target indices, scores, flags and turn rates.
   turn_rates gets the yaw and pitch rates in radians per second that keep the view on
   the moving target. Its k component gives the strength of the assistance. A target can
   affect the turn rates even if both weapon scores are zero and no object is returned.
   Mouse aiming sets k to zero. */
void __stdcall player_find_aim_target(long user_index, s_aim_target *aim_target, vector3f *turn_rates);

/* Adjusts the shot direction and returns true if the weapon score is full and the seat
   allows the resulting direction, or if distributed play uses a stored point directly.
   Unless distributed play uses a stored point directly, the shared outer angle limits
   how far a seated player's shot can turn from the direction supplied by the caller.
   A shot that exceeds this angle stops at the limit and returns false.
   stored_target must point to the unit's full aim_target, including its point, flags and scores.
   Traces a 128-unit ray along the view. The initial shot direction runs from the shot
   origin (point) to the hit or, if the ray misses, to its endpoint. The primary or
   secondary weapon score determines how far that direction bends toward the target.
   In distributed play a valid stored point sets the direction directly and returns true.
   A tracking-only shot in the port can return true and record the target without bending toward it.
   A false result can still change direction. */
bool __fastcall player_adjust_shot_direction(
	long player_index, s_unit_aim_target const *stored_target, bool primary, point3f *point, vector3f *direction);

/* Returns the product of two weights, one for angle in radians and one for distance in world units.
   Each stays at 1 through half its positive limit, falls linearly to 0 at the limit and stays 0 beyond it.
   A zero limit gives zero weight even at zero angle or distance. */
real __fastcall aim_assist_get_falloff(real angle, real maximum_angle, real distance, real maximum_distance);

#endif

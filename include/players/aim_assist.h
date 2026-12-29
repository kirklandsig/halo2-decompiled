/* Aim assistance ranks targets for a player's view and shot. player_find_aim_target supplies
   turn rates and a score for each hand. player_adjust_shot_direction uses the firing hand's score. */

#ifndef AIM_ASSIST_H
#define AIM_ASSIST_H

#include "base_definitions.h"
#include "slot_handler.h"

/* These limits govern shot assistance, turning the view and weapon tracking.
   Each weapon's shot angle and range determine which targets get shot assistance.
   Each weapon definition supplies its zoom magnification, with 1 for an unsupported level.
   The primary shot angle is divided by that scale and its range multiplied by it. Secondary shot
   limits stay unzoomed. turn_angle and turn_range limit the help in turning the view.
   Each takes the larger zoom-adjusted value of the two weapons. Seated shots share the largest
   zoom-adjusted outer or shot angle.
   flags selects the primary weapon's lock-on or homing rules for aim assistance.
   A tracking flag does not require a current target.
   The names of the flags are in aim_assist.cpp. The weapon's tracking mode is lock-on (1)
   or homing (2). An idle lock-on trigger takes precedence. It sets
   k_aim_limits_ready_to_lock_on_flag (0x20) in lock-on mode and no flag in any other mode.
   Otherwise a tracking weapon sets k_aim_limits_tracking_lock_on_flag (8) in lock-on mode
   or k_aim_limits_tracking_homing_flag (0x10) in homing mode.
   A trigger counts as tracking while waiting for a target, locking on, holding a lock
   or searching after losing it. A full charge also counts in either tracking mode.
   Targets with zero tracking range use default_tracking_range, the primary shot
   range if any flag is set and zero otherwise. */
struct s_aim_assist_weapon_limits
{
	real primary_angle;
	real primary_range;
	real turn_angle;
	real turn_range;
	real outer_angle;
	dword flags;
	real secondary_angle;
	real secondary_range;
	real default_tracking_range;
};

CHECK_OFFSET(s_aim_assist_weapon_limits, flags, 0x14);

struct s_aim_target;
struct s_unit_aim_target;

/* Chooses a local player's aim target in first person or following view.
   First clears the target indices, scores, flags and turn rates.
   turn_rates.i and .j give the target's yaw and pitch rates relative to the player in radians
   per second. Both are zero within 0.01 world units horizontally of the camera.
   turn_rates.k gives the assistance strength. Mouse aiming sets k to zero.
   With positive k and frame time, the gamepad checks whether a movement component or a stick turn rate
   exceeds the threshold in magnitude. If so, it applies a weighted share of the target's rates
   after scaling for game speed and limiting each axis.
   With both shot scores zero, a hostile target can guide the turn but leaves
   object_index at NONE. A nonhostile target keeps its index with no assistance. */
void __stdcall player_find_aim_target(long user_index, s_aim_target *aim_target, vector3f *turn_rates);

/* Adjusts the shot direction and returns true if it uses a stored point directly or accepts
   a full-strength shot without seat correction.
   stored_target must point to the unit's full aim_target, including its point, flags and scores.
   In distributed play, where the host sends individual object updates, the point flag alone suffices.
   The shot goes from shot_origin toward the stored position without testing the target,
   tracing a ray, applying the seat limit or recording the shot.
   Otherwise the function returns false before tracing if weapon limits are unavailable.
   The firing hand's stored score applies only if the game rebuilds a valid, visible hostile target.
   The game traces a 128-unit ray along the view, starting ahead of the camera by the distance
   from the camera to the aiming unit.
   The shot starts out aimed from its origin toward the hit or ray endpoint. If that direction or the
   direction to the target is too short to normalize, the caller's direction replaces it.
   The weapon score bends the shot toward the target. Tracking-only shots in the port
   skip the bend but can still record a full-strength target.
   A seated shot beyond the shared outer angle from the caller's direction stops at
   the limit and returns false. A false result can still change direction. */
bool __fastcall player_adjust_shot_direction(
	long player_index, s_unit_aim_target const *stored_target, bool primary, point3f *shot_origin, vector3f *direction);

/* Returns the product of two weights, one for angle in radians and one for distance in world units.
   Each stays at 1 through half its positive limit, falls linearly to 0 at the limit and stays 0 beyond it.
   A zero limit gives zero weight even at zero angle or distance. */
real __fastcall aim_assist_get_falloff(real angle, real maximum_angle, real distance, real maximum_distance);

#endif

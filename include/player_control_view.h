/* Local players steer their units and aim through a unit or seat camera. Scripts can watch and
   restrict their input. Here player_index selects a local user slot in g_player_control_globals. */

#ifndef PLAYER_CONTROL_VIEW_H
#define PLAYER_CONTROL_VIEW_H

#include "base_definitions.h"

union vector3f;
struct s_player_control_camera;
struct s_player_input_sample_view;
struct s_player_menu_buttons;

/* Faces forward, wrapping negative yaw into the range from zero to one full turn. */
void __fastcall player_control_point_view(long player_index, vector3f const *forward);

/* Assigns a unit or NONE. Resets targets and pitch limits and takes facing and equipment from the unit.
   Skips NONE users and, after initialization, unchanged assignments. */
void __fastcall player_control_set_unit(long player_index, long unit_index);

/* Fills in the unit or seat camera and the unit's eye position. A driver seat can use the vehicle's
   center of mass instead. Without a unit the camera is NULL and the position is untouched. */
void __fastcall player_control_get_camera(long player_index, s_player_control_camera *camera);

/* Returns the field of view of a local player at its zoom level, in radians. A zoomed angle that is not
   between 1.8 and 178.2 degrees is ignored. Without a unit the result is the camera's default. */
real __fastcall player_control_zoomed_view_angle(long player_index);

/* Clears the script flags and the units of all local players, and marks the control state as set up. */
void player_control_reset_users(void);

/* Interpolates at the absolute stick deflection, clamped to 1, then restores the sign.
   Supply at least one sample, evenly spaced from center to full deflection. */
real __fastcall player_control_sample_response_curve(short count, real const *samples, real deflection);

/* Returns the higher of the two scores of a local player's aim target. */
real __fastcall player_control_get_aim_score(long player_index);

/* Returns the aimed player index, or NONE if the player record is missing, reused or has no unit. */
long __fastcall player_control_find_aimed_player(long player_index);

/* Returns the requested zoom level, or NONE for no zoom or a NONE user. */
short __fastcall player_control_current_magnification_index(long player_index);

/* Makes the local players that aim at an object which is being deleted forget it. */
void __fastcall player_control_on_object_deleted(long datum_index);

/* Records actions including Start and Back in action_mask before applying script restrictions.
   Filters the sample in place. Use, confirm and cancel can stay blocked until their input clears. */
void __fastcall player_control_update_action_flags(
	s_player_input_sample_view *action, s_player_menu_buttons const *menu_buttons);

/* Applies turns in radians. Limits yaw relative to the seat marker and moves each pitch limit by at
   most 1/512 turn per call. Movement can pull pitch toward the camera target or back to level. */
void __stdcall player_control_apply_look_delta(long player_index, real yaw_delta, real pitch_delta);

#endif

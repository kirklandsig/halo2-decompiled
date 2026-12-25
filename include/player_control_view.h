/* The control state of the local players (g_player_control_globals): which unit each one controls, where
   it looks and aims, how far it may look up and down, and the flags by which scripts see and block the
   players' actions. */

#ifndef PLAYER_CONTROL_VIEW_H
#define PLAYER_CONTROL_VIEW_H

#include "base_definitions.h"

union vector3f;
struct s_player_control_camera;
struct s_player_input_sample_view;
struct s_player_menu_buttons;

/* Turns the view of a local player to a direction. The yaw is kept from 0 to a full turn. */
void __fastcall player_control_point_view(long player_index, vector3f const *forward);

/* Gives a local player another unit to control, or none. The control state starts anew: no targets and
   pitch limits of 85.5 degrees, with the view and the equipment choices taken from the unit. */
void __fastcall player_control_set_unit(long player_index, long unit_index);

/* Finds what a local player looks from: its own unit's camera, or its seat's when it rides. The point is
   the eye of its unit, or the vehicle's center of mass for a driver's seat with that flag. */
void __fastcall player_control_get_camera(long player_index, s_player_control_camera *camera);

/* Returns the field of view of a local player at its zoom level, in radians. A zoomed angle that is not
   between 1.8 and 178.2 degrees is ignored. Without a unit the result is the camera's default. */
real __fastcall player_control_zoomed_view_angle(long player_index);

/* Clears the script flags and the units of all local players, and marks the control state as set up. */
void player_control_reset_users(void);

/* Maps a stick position from -1 to 1 through a response curve of evenly spaced values, keeping its sign. */
real __fastcall player_control_sample_response_curve(short count, real const *samples, real deflection);

/* Returns the higher of the two scores of a local player's aim target. */
real __fastcall player_control_get_aim_score(long player_index);

/* Returns the player a local player aims at, or -1 if there is none or that player has no unit any more. */
long __fastcall player_control_find_aimed_player(long player_index);

/* Returns the zoom level of a local player, or -1 when it is not zoomed or the index is -1. */
short __fastcall player_control_current_magnification_index(long player_index);

/* Makes the local players that aim at an object which is being deleted forget it. */
void __fastcall player_control_on_object_deleted(long datum_index);

/* Records input in action_mask before applying script restrictions. */
void __fastcall player_control_update_action_flags(
	s_player_input_sample_view *action, s_player_menu_buttons const *menu_buttons);

/* Limits yaw relative to the seat marker and moves each pitch limit by at most 1/512 turn per call. */
void __stdcall player_control_apply_look_delta(long player_index, real yaw_delta, real pitch_delta);

#endif

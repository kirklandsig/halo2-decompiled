/* Reads and changes the control state of the local players: the unit they steer, the unit or seat camera
   they aim through, their zoom and their aim target. Scripts can watch and restrict their input.
   Start at player_control_apply_look_delta for the view and player_control_update_action_flags for scripts.
   Here user_index selects a local user slot in g_player_control_globals. */

#ifndef PLAYER_CONTROL_VIEW_H
#define PLAYER_CONTROL_VIEW_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_unit_definition_camera;

/* The unit a player looks from, its seat, the camera definition it looks through and the point it looks from.
   In a seat the unit is the vehicle. The view starts at the eye or the vehicle center. */
struct s_player_control_camera
{
	long unit_index;
	short seat_index;
	byte unknown06[2];
	s_unit_definition_camera *camera;
	point3f position;
};

CHECK_SIZE(s_player_control_camera, 0x18);

struct s_player_input_sample_view;
struct s_player_menu_buttons;

/* Turns the local player's view to the direction supplied in forward.
   Wraps negative yaw into the range from zero to one full turn. */
void __fastcall player_control_point_view(long user_index, vector3f const *forward);

/* Assigns a unit or NONE. Resets targets and pitch limits and takes facing and equipment from the unit.
   Skips NONE users and, after initialization, unchanged assignments. */
void __fastcall player_control_set_unit(long user_index, long unit_index);

/* Fills the caller's camera record with the unit's camera and eye position.
   In a seat, unit_index becomes the vehicle and the camera comes from the seat.
   If the seat can steer and has a third-person camera, the position is the vehicle's center of mass.
   Without a unit both indices are NONE, the camera is NULL and the position is untouched. */
void __fastcall player_control_get_camera(long user_index, s_player_control_camera *camera);

/* Returns the field of view in radians. Uses the unit's base angle unless the angle divided by
   magnification lies strictly between 1.8 and 178.2 degrees. Without a unit returns the camera default. */
real __fastcall player_control_zoomed_view_angle(long user_index);

/* Clears the script flags and the units of all local players, and marks the control state as set up. */
void player_control_reset_users(void);

/* Maps a stick deflection through a response curve, keeping its sign. Interpolates at the absolute
   deflection, clamped to 1. Supply at least one sample, evenly spaced from center to full deflection. */
real __fastcall player_control_sample_response_curve(short count, real const *samples, real deflection);

/* Returns the higher of the local player's aim assist scores for the primary and offhand weapons.
   Each score ranges from 0 to 1. Both are zero without a target. */
real __fastcall player_control_get_aim_score(long user_index);

/* Returns the handle of the player being aimed at, including the slot's identifier.
   Returns NONE for no target or if the player record is missing, reused or has no unit. */
long __fastcall player_control_find_aimed_player(long user_index);

/* Returns the requested zoom level, or NONE for no zoom or a NONE user. */
short __fastcall player_control_requested_magnification_index(long user_index);

/* Makes the local players that aim at an object which is being deleted forget it. */
void __fastcall player_control_on_object_deleted(long object_index);

/* Records actions including Start and Back in action_mask, where scripts look for them, then applies
   the scripts' restrictions to the sample. Suppressing use leaves its down bit intact.
   When suppression ends, a lock keeps a button that is still held from counting. All local players
   share the locks. The confirm or cancel lock ends with the first sample of any of them in which that
   button is up. The use lock tests the press bit and ends with the first sample.
   The gamepad reports only whether Use is down and held. The press is worked out later, on the
   simulation tick, by player_action_update_latches. */
void __fastcall player_control_update_action_flags(
	s_player_input_sample_view *action, s_player_menu_buttons const *menu_buttons);

/* Turns a local player's view by the given angles in radians. A seat limits yaw relative to its marker,
   a named position and orientation on the vehicle. Each pitch limit moves by at most 1/512 turn
   per call. Movement can pull pitch toward the camera's resting pitch or back to level. */
void __stdcall player_control_apply_look_delta(long user_index, real yaw_delta, real pitch_delta);

/* Returns pitch in radians above the horizontal, or zero if the first local player or their unit is absent. */
real __fastcall player_control_get_look_pitch(void);

/* Tells whether the first local player inverts vertical look. Returns false without a controller. */
bool player_control_is_look_inverted(void);

#endif

/* Where the first-person and following cameras of a unit look from.
   The first-person camera looks from the unit's eye. The following camera moves along a camera track as the view
   tips up or down. A track is a list of keys, each an offset from the eye or the vehicle for one pitch.
   camera_get_first_person_view and camera_get_follow_view only write a position and a direction. The other
   functions fill in a command for the observer, which moves a local player's view (camera_command.h). */

#ifndef UNIT_CAMERAS_H
#define UNIT_CAMERAS_H

#include "base_definitions.h"
#include "layout_checks.h"

union point3f;
union vector3f;
struct s_observer_command;

/* Scales the first-person field of view after zoom, before the limits of 1 and 110 degrees. Starts at 1.
   Scripts can change it. */
extern real g_camera_first_person_fov_scale;

/* Writes the position and direction of the unit's first-person view: its eye and its aim. If a vehicle seat asks
   for a camera marker (a named position and orientation on the vehicle) and the vehicle has it, both come from
   the marker. */
void __fastcall camera_get_first_person_view(long unit_index, point3f *position, vector3f *forward);

/* Fills in the command for a first-person view along the unit's aim. A seat's camera marker overrides the view.
   The scripted camera uses this to look through a unit's eyes. unit_index must name a unit. */
void __fastcall camera_build_unit_first_person_command(long unit_index, s_observer_command *command);

/* Updates the first-person camera, as camera_follow_update does the following one. Fills in the command from the
   local player's look angles and zoom.
   The view tilts with the vehicle in a seat without a third-person camera, and a seat's camera marker overrides it.
   Without a unit the command sets no view.
   previous_fov points to the last field of view, a real in radians. A new angle is stored there and blends on a
   timer of its own. input is an s_camera_update_input, and its local slot must have a player. Both are untyped
   because camera_modes_update calls every camera through one pointer type. */
void __stdcall camera_apply_player_look(void *previous_fov, void *input, s_observer_command *command);

/* Writes the position of the unit's following camera and the unit's aim direction, for aim assistance.
   The aim's pitch selects an offset on the track and its yaw turns the offset around the eye. An aim straight up or
   down gives no horizontal offset. A vehicle seat that hides the rider, allows steering or uses a third-person
   camera supplies the track instead of the unit.
   Scripts request the second track with _unit_alternate_camera_bit in s_unit_record::state_flags. If there is only
   one, it serves both choices. A missing track is replaced by the one in the globals tag. The track needs at least
   four keys in increasing pitch order. */
void __fastcall camera_get_follow_view(long unit_index, point3f *position, vector3f *aim_direction);

/* What a local player's following camera keeps between updates: the last target and track choice, to notice a
   change, and a turn added to the player's look angles. */
struct s_camera_follow_mode_state
{
	bool initialized; /* Set by the first update. Before that a new unit or seat does not blend. */
	byte unused01; /* Cleared when following starts, never read. */
	bool crouch_or_jump_held; /* A change starts a separate blend of the camera's offset. */
	byte unused03; /* Cleared when following starts, never read. */
	bool alternate; /* The last update with a target camera asked for the second track. */
	byte pad_05;
	short unused06; /* Cleared when following starts, never read. */
	long unit_index; /* The last target: the player's unit, or the vehicle in a seat. */
	short seat_index; /* The player's seat in that vehicle, or NONE. */
	byte pad_0e[2];
	real yaw; /* Radians added to the look angles, as is pitch. Both stay zero: the game sends no active camera input. */
	real pitch;
	real camera_offset_scale; /* Always 1. Multiplies the offset but not the distance back along the view direction. */
};

CHECK_OFFSET(s_camera_follow_mode_state, unit_index, 0x8);
CHECK_OFFSET(s_camera_follow_mode_state, yaw, 0x10);
CHECK_SIZE(s_camera_follow_mode_state, 0x1c);

/* Fills in the command for the following view from the player's look angles and the camera track.
   state is an s_camera_follow_mode_state and input an s_camera_update_input, untyped as above.
   The target is the player's unit or, in a seat, the vehicle with the seat's camera settings. The offset counts
   from the player's eye, or from the vehicle's center of mass if the seat can steer and has a third-person camera.
   Without a unit the command sets no view.
   Three changes blend instead of cutting:
   - A new unit or seat after the first update, or a new track choice on any update, blends the view on the
     command's common timer. A track choice does so even if both choices lead to the same track.
   - Pressing crouch or jump with neither held, or releasing the last held button, gives the offset a timer
     of its own. In a hover vehicle crouch descends and jump ascends.
   - Active camera input gives the orientation a timer of its own.
   The track needs at least four keys in increasing pitch order. */
void __stdcall camera_follow_update(void *state, void *input, s_observer_command *output);

#endif

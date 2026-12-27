/* First-person and following camera views and observer commands for a unit, its vehicle or a local player. */

#ifndef UNIT_CAMERAS_H
#define UNIT_CAMERAS_H

#include "base_definitions.h"
#include "layout_checks.h"

union point3f;
union vector3f;
struct s_observer_command;

/* Multiplier applied after zoom and before the field of view is clamped. */
extern real g_camera_first_person_fov_scale;

/* Give the point and direction of the first person view: the unit's eye position and its aim. A vehicle seat
   can supply a camera marker for both. */
void __fastcall camera_get_first_person_view(long unit_index, point3f *position, vector3f *forward);

/* Build the first person command from the unit's aim, or from a seat marker that overrides it. */
void __fastcall camera_build_unit_view_command(long object_index, s_observer_command *command);

/* Build the first person view from the look angles and zoom of the local player that s_camera_update_input
   names. That local slot must have a player assigned. Store the new field of view in radians at previous_fov
   and start a transition if it changed. The limits are 1 and 110 degrees. */
void __stdcall camera_apply_player_look(void *previous_fov, void *input, s_observer_command *command);

/* Give the point and direction of the following view. The camera track in the unit's or vehicle's definition is
   a curve of offsets from the eye. Aim pitch selects a point on it and aim yaw turns the offset around the
   eye. The direction is the unit's aim. Bit 17 of s_unit_record::state_flags
   (_unit_alternate_camera_bit in unit_cameras.cpp) selects the alternate track.
   The track used must have at least four keys. The search assumes that pitch increases along it. */
void __fastcall camera_get_follow_view(long unit_index, point3f *position, vector3f *aim_direction);

/* The following camera remembers the previous unit, seat and track choice. It adds the accumulated
   yaw and pitch to the player's view angles while camera input is active. */
struct s_camera_follow_mode_state
{
	bool initialized;
	byte unknown01; /* Cleared when following starts, never read. */
	bool crouch_or_jump_held; /* A change starts a separate blend of the camera's offset. */
	byte unknown03; /* Cleared when following starts, never read. */
	bool alternate;
	byte unknown05;
	short unknown06; /* Cleared when following starts, never read. */
	long unit_index;
	short seat_index;
	byte unknown0e[2];
	real yaw;
	real pitch;
	real camera_offset_scale; /* Multiplies the camera offset. The distance back along the view direction stays unchanged. */
};

CHECK_OFFSET(s_camera_follow_mode_state, unit_index, 0x8);
CHECK_OFFSET(s_camera_follow_mode_state, yaw, 0x10);
CHECK_SIZE(s_camera_follow_mode_state, 0x1c);

/* Build the following camera command in output from the local player's view angles and the camera track.
   Update s_camera_follow_mode_state from s_camera_update_input (camera_command.h).
   Changes of unit, seat or track use the common blend timer. The offset gets its own timer when
   the target unit switches between holding neither crouch nor jump and holding either or both.
   For a seated player the target is the vehicle. The jump button controls the brake on wheeled
   vehicles and commands ascent on hover vehicles.
   The orientation gets its own timer while camera input is active.
   The track used must have at least four keys. The search assumes that pitch increases along it. */
void __stdcall camera_follow_update(void *state, void *input, s_observer_command *output);

#endif

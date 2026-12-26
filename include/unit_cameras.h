/* First-person and following cameras for a unit or its vehicle, and the player's look controls. */

#ifndef UNIT_CAMERAS_H
#define UNIT_CAMERAS_H

#include "base_definitions.h"
#include "layout_checks.h"

union point3f;
union vector3f;
struct s_observer_command;

/* Multiplier applied after zoom and before the field of view is clamped. */
extern real g_camera_first_person_fov_scale;

/* Return eye position and aim direction. A vehicle seat can supply a camera marker for both. */
void __fastcall camera_get_first_person_view(long unit_index, point3f *position, vector3f *forward);

/* Uses the unit's aim for the first person command unless a seat marker overrides it. */
void __fastcall camera_build_unit_view_command(long object_index, s_observer_command *command);

/* Use the local player in s_camera_update_input to turn the view. Store the new field of view
   in radians at previous_fov and start a transition if it changed. The limits are 1 and 110 degrees. */
void __stdcall camera_apply_player_look(void *previous_fov, void *input, s_observer_command *command);

/* Aim pitch selects a point on the camera track. Aim yaw turns the offset around the eye.
   The view follows the unit's aim. _unit_alternate_camera_bit selects the alternate track. */
void __fastcall camera_get_follow_view(long unit_index, point3f *position, vector3f *forward);

/* The following camera remembers the previous unit, seat and track choice. It adds the accumulated
   yaw and pitch to the player's view angles while camera input is active. */
struct s_camera_follow_mode_state
{
	bool initialized;
	byte unknown01; /* Cleared when following starts, never read. */
	bool constrained;
	byte unknown03; /* Cleared when following starts, never read. */
	bool alternate;
	byte unknown05;
	short unknown06; /* Cleared when following starts, never read. */
	long unit_index;
	short seat_index;
	byte unknown0e[2];
	real yaw;
	real pitch;
	real scale;
};

CHECK_OFFSET(s_camera_follow_mode_state, unit_index, 0x8);
CHECK_OFFSET(s_camera_follow_mode_state, yaw, 0x10);
CHECK_SIZE(s_camera_follow_mode_state, 0x1c);

/* Update s_camera_follow_mode_state from s_camera_update_input. Blend the target, offset and
   orientation separately as the camera follows the unit. */
void __stdcall camera_follow_update(void *state, void *input, s_observer_command *output);

#endif

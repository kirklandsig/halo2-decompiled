/* Gamepad preferences and the actions each local player gets from the current button and stick layouts. */

#ifndef PLAYER_INPUT_LIFECYCLE_H
#define PLAYER_INPUT_LIFECYCLE_H

#include "gamepad_preferences.h"
#include "input_gamepads.h"

/* One gamepad's input for this frame, after the player's button and stick layouts. input_apply_layouts
   fills it for each connected gamepad. For a disconnected one it only clears has_mapped_state in
   s_player_gamepad_storage, so the last input stays here. Frame counts and hold times are indexed by
   action (e_gamepad_action). A frame count rises to 255 on consecutive down samples and resets to zero
   on an up sample. Analog buttons use the previous pressure sample. Digital buttons use the current one.
   The look values are stick deflections before the game applies the turn rate. */
struct s_player_control_gamepad_state
{
	byte button_frame_count[k_gamepad_action_count];
	word button_hold_time[k_gamepad_action_count]; /* Hold times are in milliseconds. */
	real left_trigger_pressure;
	real right_trigger_pressure;
	real move_forward;
	real move_left;
	real look_yaw;
	real look_pitch;
	real uninverted_pitch;
	byte dual_fire_action_index;  /* Action used to fire the offhand weapon. */
	byte b_button_action_index;  /* First action mapped to B, or melee if none is mapped. */
	bool are_triggers_swapped;  /* True when the left trigger fires the main weapon. */
	byte unknown4f;
};

CHECK_SIZE(s_player_control_gamepad_state, 0x50);

/* g_input_gamepad_globals holds the preferences and latest input for all four controllers.
   The console keeps the grace timer separately. */
struct s_player_gamepad_storage
{
	s_gamepad_preferences preferences[k_maximum_gamepads];
	s_player_control_gamepad_state mapped[k_maximum_gamepads];
	dword change_grace_start_time;  /* GetTickCount in milliseconds, used here only by the port. */
	byte has_mapped_state[k_maximum_gamepads];
	byte initialized;
	byte unknown1b9[3];
};
CHECK_OFFSET(s_player_gamepad_storage, mapped, 0x70);
CHECK_OFFSET(s_player_gamepad_storage, change_grace_start_time, 0x1b0);
CHECK_OFFSET(s_player_gamepad_storage, has_mapped_state, 0x1b4);
CHECK_OFFSET(s_player_gamepad_storage, initialized, 0x1b8);
CHECK_SIZE(s_player_gamepad_storage, 0x1bc);

/* Clears gamepad preferences, button states and connection flags. Only the PC version also clears the
   start time of the grace period for gamepad changes. */
void player_input_clear_all(void);

/* Sets the four gamepads to their defaults, records which are connected and starts a grace period of two
   seconds, in which plugging a gamepad in or out does not end a movie. If the first gamepad was plugged in
   more than two seconds ago, a change can still end the movie. */
void input_gamepad_state_initialize(void);

#endif

/* INPUT_GAMEPADS.H: the gamepad state input_gamepads.cpp keeps for each gamepad */

#ifndef INPUT_GAMEPADS_H
#define INPUT_GAMEPADS_H

#include "base_definitions.h"
#include <stddef.h>

enum
{
	k_maximum_gamepads = 4,
	k_gamepad_analog_button_count = 8,
	k_gamepad_button_count = 8,
	k_gamepad_thumbstick_axis_count = 4
};

struct s_input_controller_sample
{
	byte analog_buttons[k_gamepad_analog_button_count];
	byte analog_button_thresholds[k_gamepad_analog_button_count];
	union
	{
		struct
		{
			byte analog_button_frames_down[k_gamepad_analog_button_count];
			byte button_frames_down[k_gamepad_button_count];
			word analog_button_msec_down[k_gamepad_analog_button_count];
			word button_msec_down[k_gamepad_button_count];
			short thumbsticks[k_gamepad_thumbstick_axis_count];
		};
		byte values[0x38];
	};
};

typedef s_input_controller_sample s_input_state;

struct s_gamepad_rumble
{
	word left;
	word right;
};

struct s_saved_game_drive
{
	word utility_drive : 1;
	word unused : 15;
};

/* The input initializer clears 0x1b0 bytes and sets bit zero of the
   mounted-storage mask. Saved-game paths use that bit for the utility drive. */
struct s_input_globals
{
	bool initialized;
	bool suppressed;
	bool feedback_suppressed;
	byte unknown03;
	dword update_time;
	union
	{
		word memory_units;
		s_saved_game_drive saved_game_drive;
	};
	char memory_unit_drive_letters[8];
	byte unknown12[2];
	void *gamepads[k_maximum_gamepads];
	s_input_controller_sample gamepad_states[k_maximum_gamepads];
	long gamepad_types[k_maximum_gamepads];
	s_input_controller_sample suppressed_gamepad_state;
	s_gamepad_rumble rumble[k_maximum_gamepads];
	dword memory_unit_change_time;
};

typedef char assert_input_state_size[(sizeof(s_input_state) == 0x48) ? 1 : -1];
typedef char assert_input_state_values[(offsetof(s_input_state, values) == 0x10) ? 1 : -1];
typedef char assert_input_suppressed[(offsetof(s_input_globals, suppressed) == 1) ? 1 : -1];
typedef char assert_input_globals_size[(sizeof(s_input_globals) == 0x1b0) ? 1 : -1];
typedef char assert_input_storage_mask[(offsetof(s_input_globals, saved_game_drive) == 8) ? 1 : -1];
typedef char assert_input_gamepads[(offsetof(s_input_globals, gamepads) == 0x14) ? 1 : -1];
typedef char assert_input_states[(offsetof(s_input_globals, gamepad_states) == 0x24) ? 1 : -1];
typedef char assert_input_types[(offsetof(s_input_globals, gamepad_types) == 0x144) ? 1 : -1];
typedef char assert_input_suppressed_state[(offsetof(s_input_globals, suppressed_gamepad_state) == 0x154) ? 1 : -1];

extern s_input_globals g_input_globals;
#define g_input_suppressed (g_input_globals.suppressed)
#define g_saved_game_drive_mask (g_input_globals.saved_game_drive)
#define g_input_gamepad_handles (g_input_globals.gamepads)
#define g_input_gamepad_states (g_input_globals.gamepad_states)
#define g_input_suppressed_gamepad_state (g_input_globals.suppressed_gamepad_state)
#define g_input_memory_unit_change_time (g_input_globals.memory_unit_change_time)

s_input_controller_sample const *input_current_buttons_and_sticks(short gamepad_index);

#endif

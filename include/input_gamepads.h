/* The input system tracks button presses, stick positions and rumble for four gamepads.
   It also keeps the drive letters of mounted memory units. */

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

/* The button map indexes all 16 frame counts through values, with the analog buttons first.
   The hold times in milliseconds follow in the same order. */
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

/* At startup the game clears all 0x1b0 bytes and sets bit 0 of the storage mask for the utility drive.
   Bits 1 through 8 correspond to the eight memory unit drive letters. */
struct s_input_globals
{
	bool initialized;
	/* Is set while input is ignored and an empty gamepad state is used for every player */
	bool suppressed;
	bool feedback_suppressed;
	byte unknown03;
	dword update_time;
	union
	{
		word memory_units;
		/* Holds one bit for each mounted save drive; the first is the built-in drive */
		s_saved_game_drive saved_game_drive;
	};
	char memory_unit_drive_letters[8];
	byte unknown12[2];
	/* Holds the open device of each gamepad, or null for a port without one */
	void *gamepads[k_maximum_gamepads];
	/* Holds the buttons and sticks last read from each gamepad */
	s_input_controller_sample gamepad_states[k_maximum_gamepads];
	long gamepad_types[k_maximum_gamepads];
	/* Holds the empty gamepad state that is used while input is suppressed */
	s_input_controller_sample suppressed_gamepad_state;
	s_gamepad_rumble rumble[k_maximum_gamepads];
	/* Holds the time a memory unit was last put in or taken out, in milliseconds */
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

/* A disconnected gamepad returns NULL. Suppressing input gives connected gamepads a blank sample. */
s_input_controller_sample const *input_current_buttons_and_sticks(short gamepad_index);

#endif

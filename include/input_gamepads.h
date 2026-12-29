/* The input system tracks button presses, stick positions and rumble for four gamepads.
   It also tells which drives are mounted. The record has room for the drive letters of eight memory
   units, but nothing in src/ fills it, so only the built-in drive 0 is ever mounted. */

#ifndef INPUT_GAMEPADS_H
#define INPUT_GAMEPADS_H

#include "base_definitions.h"
#include "gamepad_buttons.h"
#include <stddef.h>
#include "layout_checks.h"

enum
{
	k_maximum_gamepads = 4,
	k_gamepad_analog_button_count = 8,
	k_gamepad_button_count = 8, /* Digital buttons only. */
	k_gamepad_thumbstick_axis_count = 4,
	k_maximum_memory_units = 8
};

/* The order of s_input_controller_sample::thumbsticks. */
enum e_gamepad_thumbstick_axis
{
	_thumbstick_left_x = 0,
	_thumbstick_left_y,
	_thumbstick_right_x,
	_thumbstick_right_y
};

enum e_gamepad_type
{
	_gamepad_type_none = 0,
	_gamepad_type_standard,
	_gamepad_type_alternate
};

/* The number of frames that a button has been down on the first frame of a press. */
enum { k_first_button_frame = 1 };

/* Input keeps the last successful sample for each port. For each button it counts the frames and the milliseconds
   that the button has been down, or zero while it is up. Both counts stop at their highest value.
   The analog buttons come first and the digital ones follow, in the order of e_gamepad_button. */
struct s_input_controller_sample
{
	byte analog_buttons[k_gamepad_analog_button_count]; /* Latest pressures, 0 to 255. */
	/* The previous pressure must exceed this threshold to count as down. */
	byte analog_button_thresholds[k_gamepad_analog_button_count];
	union
	{
		struct
		{
			byte analog_button_frames_down[k_gamepad_analog_button_count];
			byte button_frames_down[k_gamepad_button_count];
			word analog_button_msec_down[k_gamepad_analog_button_count];
			word button_msec_down[k_gamepad_button_count];
			/* e_gamepad_thumbstick_axis selects one. The dead zone is already removed. */
			short thumbsticks[k_gamepad_thumbstick_axis_count];
		};
		/* The frame counts of all buttons, analog and digital, by e_gamepad_button. */
		byte all_button_frames_down[k_all_gamepad_buttons_count];
	};
};

/* Motor speeds requested for one port, from 0 to 65535. The motors stop while paused, outside
   play or while input or feedback is suppressed. */
struct s_gamepad_rumble
{
	word left;
	word right;
};

/* The built-in drive occupies the low bit of the input system's mounted drive mask. */
struct s_saved_game_drive
{
	word is_hard_disk_mounted : 1;
	word unused : 15;
};

/* The input system tracks open pads, samples, motor speeds and mounted drives.
   In memory_units, bit 0 represents the built-in drive. Bits 1 through 8 correspond to the eight letters
   in memory_unit_drive_letters. */
struct s_input_globals
{
	bool initialized;
	/* Connected gamepads return a blank sample while this flag is set.
	   input_update_all clears it, and nothing in src/ sets it. */
	bool suppressed;
	bool feedback_suppressed;
	byte unknown03;
	dword update_time; /* Milliseconds at the last input update. */
	union
	{
		word memory_units;
		/* The is_hard_disk_mounted field names bit 0 of memory_units. */
		s_saved_game_drive saved_game_drive;
	};
	char memory_unit_drive_letters[k_maximum_memory_units];
	byte unknown12[2];
	/* Each port holds an open gamepad or a null pointer. */
	void *gamepads[k_maximum_gamepads];
	s_input_controller_sample gamepad_states[k_maximum_gamepads];
	long gamepad_types[k_maximum_gamepads];
	s_input_controller_sample suppressed_gamepad_state;
	s_gamepad_rumble rumble[k_maximum_gamepads];
	/* This records the last memory unit insertion or removal in milliseconds. */
	dword memory_unit_change_time;
};

CHECK_SIZE(s_input_controller_sample, 0x48);
CHECK_OFFSET(s_input_controller_sample, all_button_frames_down, 0x10);
CHECK_OFFSET(s_input_globals, suppressed, 1);
CHECK_SIZE(s_input_globals, 0x1b0);
CHECK_OFFSET(s_input_globals, saved_game_drive, 8);
CHECK_OFFSET(s_input_globals, gamepads, 0x14);
CHECK_OFFSET(s_input_globals, gamepad_states, 0x24);
CHECK_OFFSET(s_input_globals, gamepad_types, 0x144);
CHECK_OFFSET(s_input_globals, suppressed_gamepad_state, 0x154);

extern s_input_globals g_input_globals;

/* Returns the port's last successful sample, a blank sample while input is suppressed,
   or NULL if disconnected. gamepad_index selects a port from 0 to 3. */
s_input_controller_sample const *input_current_buttons_and_sticks(short gamepad_index);

/* Returns the port's last successful sample, a blank sample while input is suppressed,
   or NULL if disconnected. The function is inline where the original has it inline. */
__forceinline s_input_controller_sample *input_current_buttons_and_sticks_inlined(short slot)
{
	s_input_controller_sample *result = NULL;
	if (g_input_globals.gamepads[slot])
	{
		if (g_input_globals.suppressed)
			result = &g_input_globals.suppressed_gamepad_state;
		else
			result = &g_input_globals.gamepad_states[slot];
	}
	return result;
}

/* Sets up gamepads and headsets and returns true if input is initialized.
   It marks the utility drive mounted and takes the first sample. */
bool __fastcall input_open_devices(void);

/* Closes all open gamepads and clears their handles. */
void __fastcall input_close_all(void);

/* Closes removed pads and opens new ones. Reports removals in bits 0 through 3 and insertions in bits
   12 through 15 to input_on_gamepad_change. Memory unit changes only update their timestamp. */
void __fastcall input_update_device_changes(void);

/* Clears input suppression, checks device changes, reads pads and sends rumble.
   It does nothing before initialization. Each update adds at most 100 ms to button hold times. */
void __fastcall input_update_all(void);

/* Returns the port's e_gamepad_type, or _gamepad_type_none for an absent or unrecognized pad. */
long __fastcall input_get_gamepad_type(short gamepad_index);

/* Looks up the drive letter of a memory unit and returns whether it is mounted. Writes 'u' for drive 0,
   the built-in one, or the mounted letter for drives 1 through 8. An unmounted drive writes zero. */
bool __fastcall memory_unit_get_drive_letter(long memory_unit, char *drive_letter);

/* Stores the left and right motor speeds for the next input update. Stores zero for both if the
   signed-in player has disabled vibration. */
void __fastcall input_set_gamepad_rumble(short gamepad_index, word left, word right);

/* Tells whether a button is held down on any of the four gamepads. button_index is an e_gamepad_button. */
bool __fastcall input_is_button_down(long button_index);

#endif

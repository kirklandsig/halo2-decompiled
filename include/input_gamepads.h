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
	/* Connected gamepads return a blank sample while this flag is set. */
	bool suppressed;
	bool feedback_suppressed;
	byte unknown03;
	dword update_time;
	union
	{
		word memory_units;
		/* The utility_drive field names bit 0 of memory_units. */
		s_saved_game_drive saved_game_drive;
	};
	char memory_unit_drive_letters[8];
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

/* The first input sample follows setup for four gamepads and four headsets. */
bool __fastcall input_open_devices(void);

void __fastcall input_close_all(void);

/* Bits 0 through 3 report removals and bits 12 through 15 report insertions, one bit per port. Memory unit
   changes have their own timestamp and do not affect movie playback. */
void __fastcall input_update_device_changes(void);

/* Suppression lasts until the next update. Each update adds at most 100 ms to button hold times. */
void __fastcall input_update_all(void);

/* A standard gamepad returns 1, the alternate model returns 2 and an absent or unknown one returns 0. */
long __fastcall input_get_gamepad_type(short gamepad_index);

/* Drive 0 is the built-in utility drive. An unmounted drive clears the letter and returns false. */
bool __fastcall memory_unit_get_drive_letter(long memory_unit, char *drive_letter);

/* If a signed-in player disables vibration, the next rumble request uses zero for both motors. */
void __fastcall input_set_gamepad_rumble(short gamepad_index, word left, word right);

#endif

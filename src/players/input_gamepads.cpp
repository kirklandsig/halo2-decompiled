// @flags /O2 /Ob1 /Gr
/* Tracks gamepads and memory units. For missing controllers see player_slots_update.cpp.
   Start with input_update_all. It checks for device changes, reads buttons and sticks,
   measures how long buttons stay down and sends rumble settings to connected gamepads. */

#include "base_definitions.h"
#include "globals.h"
#include "input_gamepads.h"
#include <xtl.h>
#include <string.h>
#include "input_gamepad_preferences.h"
#include "value_limits.h"

/* This macro is credited to Bungie. Nothing in this file uses it. */
#ifndef CEILING
#define CEILING(n,ceiling) ((n)>(ceiling)?(ceiling):(n))
#endif

/* The limits for reading the gamepads. An analog button counts as down if its previous pressure exceeds
   the threshold. While the button is down, its threshold can rise to 32 below the new pressure.
   While it is up, the threshold can fall to 64 above the new pressure. */
enum
{
	k_maximum_update_milliseconds = 100,
	k_thumbstick_dead_zone = 9000,
	k_thumbstick_maximum = 32767,
	k_thumbstick_minimum = -32768,
	k_analog_button_release_margin = 0x20,
	k_analog_button_press_margin = 0x40,
	k_maximum_frames_down = 0xff,
	k_maximum_msec_down = 0xffff,
	k_analog_button_maximum = 0xff
};

/* The devices that came or went, as input_on_gamepad_change takes them: a bit for each port. */
enum
{
	k_gamepad_0_removed_flag = 1 << 0,
	k_gamepad_1_removed_flag = 1 << 1,
	k_gamepad_2_removed_flag = 1 << 2,
	k_gamepad_3_removed_flag = 1 << 3,
	k_gamepad_0_inserted_flag = 1 << 12,
	k_gamepad_1_inserted_flag = 1 << 13,
	k_gamepad_2_inserted_flag = 1 << 14,
	k_gamepad_3_inserted_flag = 1 << 15
};

XINPUT_FEEDBACK g_input_gamepad_feedback[k_maximum_gamepads];
s_input_globals g_input_globals;

/* Analog buttons select pressure bytes. Digital buttons select bits in the button mask. */
extern byte const g_input_analog_button_index_table[k_gamepad_analog_button_count] = { 0, 1, 2, 3, 4, 5, 6, 7 };
extern byte const g_input_digital_button_mask_table[k_gamepad_button_count] =
	{ 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80 };

// Sets up gamepads and headsets, takes the first input sample and returns true if input is initialized.
// @retail 0x1248b0
bool input_open_devices(void)
{
	XDEVICE_PREALLOC_TYPE device_types[] =
	{
		{ XDEVICE_TYPE_GAMEPAD, k_maximum_gamepads },
		{ XDEVICE_TYPE_VOICE_MICROPHONE, k_maximum_gamepads },
		{ XDEVICE_TYPE_VOICE_HEADPHONE, k_maximum_gamepads }
	};

	XInitDevices(NUMBEROF(device_types), device_types);
	memset(&g_input_globals, 0, sizeof(g_input_globals));
	g_input_globals.memory_units |= 1; /* the utility drive, which is built in */
	g_input_globals.initialized = true;
	input_update_all();

	return g_input_globals.initialized;
}

// Closes all open gamepads.
// @retail 0x124920
void input_close_all(void)
{
	for (short i = 0; i < k_maximum_gamepads; i++)
	{
		if (g_input_globals.gamepads[i])
		{
			XInputClose(g_input_globals.gamepads[i]);
			g_input_globals.gamepads[i] = NULL;
		}
	}
}

// Opens the gamepads that were plugged in, closes those that were pulled out and passes the changes on.
// input_on_gamepad_change can end a movie. For the reconnect prompt, player_slots_update
// in player_slots_update.cpp checks the open gamepad handles separately.
// @retail 0x124aa0
void input_update_device_changes(void)
{
	dword device_changes = 0;
	dword insertions;
	dword removals;
	dword memory_unit_insertions;
	dword memory_unit_removals;

	if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals))
	{
		for (short i = 0; i < k_maximum_gamepads; i++)
		{
			dword mask = 1 << i;

			if ((removals & mask) && g_input_globals.gamepads[i])
			{
				XInputClose(g_input_globals.gamepads[i]);
				g_input_globals.gamepads[i] = NULL;
			}
			if (insertions & mask)
			{
				g_input_globals.gamepad_types[i] = _gamepad_type_none;
				g_input_globals.gamepads[i] = XInputOpen(XDEVICE_TYPE_GAMEPAD, i, XDEVICE_NO_SLOT, NULL);
				if (g_input_globals.gamepads[i])
				{
					XINPUT_CAPABILITIES capabilities;

					if (XInputGetCapabilities(g_input_globals.gamepads[i], &capabilities) == ERROR_SUCCESS)
					{
						if (capabilities.SubType == XINPUT_DEVSUBTYPE_GC_GAMEPAD)
							g_input_globals.gamepad_types[i] = _gamepad_type_standard;
						else if (capabilities.SubType == XINPUT_DEVSUBTYPE_GC_GAMEPAD_ALT)
							g_input_globals.gamepad_types[i] = _gamepad_type_alternate;
					}
				}
			}
		}

		/* Pack removals into bits 0 through 3 and insertions into bits 12 through 15. */
		if (removals & 1)
			device_changes = k_gamepad_0_removed_flag;
		if (removals & 2)
			device_changes |= k_gamepad_1_removed_flag;
		if (removals & 4)
			device_changes |= k_gamepad_2_removed_flag;
		if (removals & 8)
			device_changes |= k_gamepad_3_removed_flag;
		if (insertions & 1)
			device_changes |= k_gamepad_0_inserted_flag;
		if (insertions & 2)
			device_changes |= k_gamepad_1_inserted_flag;
		if (insertions & 4)
			device_changes |= k_gamepad_2_inserted_flag;
		if (insertions & 8)
			device_changes |= k_gamepad_3_inserted_flag;
	}

	if (XGetDeviceChanges(XDEVICE_TYPE_MEMORY_UNIT, &memory_unit_insertions, &memory_unit_removals))
		g_input_globals.memory_unit_change_time = GetTickCount();

	input_on_gamepad_change(device_changes);
}

// Removes the dead zone around the middle of a stick axis. Readings inside it give zero.
// Rescaling the rest preserves both ends of the axis.
PRIVATE inline short input_thumbstick_dead_zone(short value)
{
	short result = 0;

	if (value > k_thumbstick_dead_zone)
		result = (short)((value - k_thumbstick_dead_zone) * k_thumbstick_maximum /
			(k_thumbstick_maximum - k_thumbstick_dead_zone));
	if (value < -k_thumbstick_dead_zone)
		result = (short)((value + k_thumbstick_dead_zone) * k_thumbstick_minimum /
			(k_thumbstick_minimum + k_thumbstick_dead_zone));

	return result;
}

// Reads the pads: pressures, sticks, and how long each button has been down, up to a maximum. On the console the
// test for a failed read never fires, because the read answers with zero or a positive error number. For a pad that was
// just pulled out it hands over the last data once more, and that counts as a new sample. The port's read answers with
// a negative number then, and the pad keeps its last sample.
// @retail 0x124c00
void input_read_gamepads(long milliseconds)
{
	for (short i = 0; i < k_maximum_gamepads; i++)
	{
		XINPUT_STATE state;

		if (!g_input_globals.gamepads[i] || !SUCCEEDED(XInputGetState(g_input_globals.gamepads[i], &state)))
			continue;

		s_input_controller_sample *gamepad = &g_input_globals.gamepad_states[i];
		short j;

		for (j = 0; j < k_gamepad_analog_button_count; j++)
		{
			// Hold times use the previous pressure. The new pressure can raise the
			// threshold while the button is down and lower it while the button is up.
			bool down = gamepad->analog_buttons[j] > gamepad->analog_button_thresholds[j];
			byte threshold;

			gamepad->analog_buttons[j] = state.Gamepad.bAnalogButtons[g_input_analog_button_index_table[j]];
			gamepad->analog_button_frames_down[j] = down ? MIN(gamepad->analog_button_frames_down[j] + 1,
				k_maximum_frames_down) : 0;
			gamepad->analog_button_msec_down[j] = down ? MIN(gamepad->analog_button_msec_down[j] + milliseconds,
				k_maximum_msec_down) : 0;

			byte value = gamepad->analog_buttons[j];
			if (down)
			{
				threshold = value < k_analog_button_release_margin ? 0 :
					value - k_analog_button_release_margin;
				if (threshold > gamepad->analog_button_thresholds[j])
					gamepad->analog_button_thresholds[j] = threshold;
			}
			else
			{
				threshold = value > k_analog_button_maximum - k_analog_button_press_margin ? k_analog_button_maximum :
					value + k_analog_button_press_margin;
				if (threshold < gamepad->analog_button_thresholds[j])
					gamepad->analog_button_thresholds[j] = threshold;
			}
		}

		for (j = 0; j < k_gamepad_button_count; j++)
		{
			bool down = (word)(g_input_digital_button_mask_table[j] & state.Gamepad.wButtons) > 0;

			gamepad->button_frames_down[j] = down ? MIN(gamepad->button_frames_down[j] + 1, k_maximum_frames_down) : 0;
			gamepad->button_msec_down[j] = down ? MIN(gamepad->button_msec_down[j] + milliseconds,
				k_maximum_msec_down) : 0;
		}

		gamepad->thumbsticks[_thumbstick_left_x] = input_thumbstick_dead_zone(state.Gamepad.sThumbLX);
		gamepad->thumbsticks[_thumbstick_left_y] = input_thumbstick_dead_zone(state.Gamepad.sThumbLY);
		gamepad->thumbsticks[_thumbstick_right_x] = input_thumbstick_dead_zone(state.Gamepad.sThumbRX);
		gamepad->thumbsticks[_thumbstick_right_y] = input_thumbstick_dead_zone(state.Gamepad.sThumbRY);
	}
}

// Sends the rumble settings to the pads. Both motors stop outside play, during a pause or while input or feedback
// is suppressed.
// A pending request must finish before the next one can use its buffer.
// @retail 0x124ee0
void input_send_rumble(void)
{
	bool stopped = g_input_globals.feedback_suppressed || g_input_globals.suppressed;

	if (!g_current_game || !g_current_game->is_running || g_game_time_globals->active && g_game_time_globals->is_paused)
		stopped = true;

	XINPUT_FEEDBACK *feedback = g_input_gamepad_feedback;

	for (short i = 0; i < k_maximum_gamepads; i++, feedback++)
	{
		if (!g_input_globals.gamepads[i])
			continue;

		if (feedback->Header.dwStatus == ERROR_SUCCESS)
		{
			feedback->Rumble.wLeftMotorSpeed = stopped ? 0 : g_input_globals.rumble[i].left;
			feedback->Rumble.wRightMotorSpeed = stopped ? 0 : g_input_globals.rumble[i].right;
			XInputSetState(g_input_globals.gamepads[i], feedback);
		}
		else if (feedback->Header.dwStatus != ERROR_IO_PENDING)
		{
			feedback->Header.dwStatus = ERROR_SUCCESS;
		}
	}
}

// Checks for device changes, reads the gamepads and sends rumble settings.
// Clears input suppression before polling and limits how much time each update adds to button hold times.
// @retail 0x124950
void input_update_all(void)
{
	if (!g_input_globals.initialized)
		return;

	dword time = GetTickCount();
	long elapsed = time - g_input_globals.update_time;
	long milliseconds = PIN(elapsed, 0, k_maximum_update_milliseconds);

	g_input_globals.suppressed = false;
	g_input_globals.update_time = time;
	input_update_device_changes();
	input_read_gamepads(milliseconds);
	input_send_rumble();
}

// Gives the sample of a pad: a blank one while input is suppressed, or NULL without a pad.
// @retail 0x1249a0
s_input_controller_sample const *input_current_buttons_and_sticks(short gamepad_index)
{
	s_input_controller_sample const *result = NULL;

	if (g_input_globals.gamepads[gamepad_index])
	{
		if (g_input_globals.suppressed)
			result = &g_input_globals.suppressed_gamepad_state;
		else
			result = &g_input_globals.gamepad_states[gamepad_index];
	}
	return result;
}

/* Tells the standard gamepad from the alternate model. An absent or unknown one has no type. */
// @retail 0x1249d0
long input_get_gamepad_type(short gamepad_index)
{
	if (g_input_globals.gamepads[gamepad_index])
		return g_input_globals.gamepad_types[gamepad_index];
	return _gamepad_type_none;
}

// Looks up the drive letter of a memory unit and returns whether it is mounted.
// Drive 0 is the built-in utility drive. An unmounted drive clears the letter.
// Only drive 0 is ever mounted: nothing in src/ sets the bits or letters of drives 1 through 8.
// @retail 0x1249f0
bool memory_unit_get_drive_letter(long memory_unit, char *drive_letter)
{
	dword mask = 1 << memory_unit;

	if (g_input_globals.memory_units & mask)
	{
		if (memory_unit)
			*drive_letter = g_input_globals.memory_unit_drive_letters[memory_unit - 1];
		else
			*drive_letter = 'u';
	}
	else
	{
		*drive_letter = 0;
	}
	return (g_input_globals.memory_units & mask) ? true : false;
}

// Stores the requested motor speeds for a gamepad. A signed-in player who has disabled vibration
// gets zero for both motors. input_send_rumble decides when to send the speeds or stop the motors.
// @retail 0x124a40
void input_set_gamepad_rumble(short gamepad_index, word left, word right)
{
	bool enabled = true;

	if (TEST_FIELD_BIT(g_player_slots[gamepad_index].signed_in))
		enabled = !TEST_FIELD_BIT(g_player_slots[gamepad_index].settings.vibration_disabled);

	if (enabled)
	{
		g_input_globals.rumble[gamepad_index].left = left;
		g_input_globals.rumble[gamepad_index].right = right;
	}
	else
	{
		g_input_globals.rumble[gamepad_index].left = 0;
		g_input_globals.rumble[gamepad_index].right = 0;
	}
}

static inline long next_index(long index, long maximum)
{
	long result = NONE;
	if (index >= 0 && index < maximum)
		result = index + 1;
	return result;
}

// Tells whether a button is held down on any of the four gamepads.
// @retail 0x23e400
bool input_is_button_down(long button_index)
{
	bool result = false;

	for (long i = 0; i != NONE; i = next_index(i, k_maximum_gamepads - 1))
	{
		short slot = (short)i;
		s_input_controller_sample *state = input_current_buttons_and_sticks_inlined(slot);
		if (state && state->all_button_frames_down[button_index])
			result = true;
	}
	return result;
}

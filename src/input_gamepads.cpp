// @flags /O2 /Ob1 /Gr
/* INPUT_GAMEPADS.CPP: gamepads, rumble and memory units through XInput */

#include "base_definitions.h"
#include "globals.h"
#include "input_gamepads.h"
#include <xtl.h>
#include <string.h>

/* Bungie's macros, as in Halo CE's cseries.h */
#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif
#ifndef CEILING
#define CEILING(n,ceiling) ((n)>(ceiling)?(ceiling):(n))
#endif
#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : CEILING((n),(ceiling)))
#endif

enum
{
	k_maximum_update_milliseconds = 100,
	k_thumbstick_dead_zone = 9000,
	k_analog_button_release_margin = 0x20,
	k_analog_button_press_margin = 0x40
};

XINPUT_FEEDBACK g_input_gamepad_feedback[k_maximum_gamepads];
s_input_globals g_input_globals;

/* which byte of XINPUT_GAMEPAD::bAnalogButtons each analog button reads, and
   the XINPUT_GAMEPAD::wButtons bit of each digital button */
extern byte const g_input_analog_button_index_table[k_gamepad_analog_button_count] = { 0, 1, 2, 3, 4, 5, 6, 7 };
extern byte const g_input_digital_button_mask_table[k_gamepad_button_count] = { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80 };

void input_on_gamepad_change(dword device_changes);

void input_update_all(void);

// Prepares the gamepad and headset devices, clears the input state and reads the gamepads once.
// @retail 0x1248b0
bool input_open_devices(void)
{
	XDEVICE_PREALLOC_TYPE device_types[] =
	{
		{ XDEVICE_TYPE_GAMEPAD, k_maximum_gamepads },
		{ XDEVICE_TYPE_VOICE_MICROPHONE, k_maximum_gamepads },
		{ XDEVICE_TYPE_VOICE_HEADPHONE, k_maximum_gamepads }
	};

	XInitDevices(sizeof(device_types) / sizeof(device_types[0]), device_types);
	memset(&g_input_globals, 0, sizeof(g_input_globals));
	g_input_globals.memory_units |= 1;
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
				g_input_globals.gamepad_types[i] = 0;
				g_input_globals.gamepads[i] = XInputOpen(XDEVICE_TYPE_GAMEPAD, i, XDEVICE_NO_SLOT, NULL);
				if (g_input_globals.gamepads[i])
				{
					XINPUT_CAPABILITIES capabilities;

					if (XInputGetCapabilities(g_input_globals.gamepads[i], &capabilities) == ERROR_SUCCESS)
					{
						if (capabilities.SubType == XINPUT_DEVSUBTYPE_GC_GAMEPAD)
							g_input_globals.gamepad_types[i] = 1;
						else if (capabilities.SubType == XINPUT_DEVSUBTYPE_GC_GAMEPAD_ALT)
							g_input_globals.gamepad_types[i] = 2;
					}
				}
			}
		}

		if (removals & 1)
			device_changes = 0x1;
		if (removals & 2)
			device_changes |= 0x2;
		if (removals & 4)
			device_changes |= 0x4;
		if (removals & 8)
			device_changes |= 0x8;
		if (insertions & 1)
			device_changes |= 0x1000;
		if (insertions & 2)
			device_changes |= 0x2000;
		if (insertions & 4)
			device_changes |= 0x4000;
		if (insertions & 8)
			device_changes |= 0x8000;
	}

	if (XGetDeviceChanges(XDEVICE_TYPE_MEMORY_UNIT, &memory_unit_insertions, &memory_unit_removals))
		g_input_globals.memory_unit_change_time = GetTickCount();

	input_on_gamepad_change(device_changes);
}

PRIVATE inline short input_thumbstick_dead_zone(short value)
{
	short result = 0;

	if (value > k_thumbstick_dead_zone)
		result = (short)((value - k_thumbstick_dead_zone) * 32767 / (32767 - k_thumbstick_dead_zone));
	if (value < -k_thumbstick_dead_zone)
		result = (short)((value + k_thumbstick_dead_zone) * -32768 / (-32768 + k_thumbstick_dead_zone));

	return result;
}

// Reads each gamepad: its buttons, how long each has been held, and the sticks past the dead zone.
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
			bool down = gamepad->analog_buttons[j] > gamepad->analog_button_thresholds[j];
			byte threshold;

			gamepad->analog_buttons[j] = state.Gamepad.bAnalogButtons[g_input_analog_button_index_table[j]];
			gamepad->analog_button_frames_down[j] = down ? MIN(gamepad->analog_button_frames_down[j] + 1, 0xff) : 0;
			gamepad->analog_button_msec_down[j] = down ? MIN(gamepad->analog_button_msec_down[j] + milliseconds, 0xffff) : 0;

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
				threshold = value > 0xff - k_analog_button_press_margin ? 0xff :
					value + k_analog_button_press_margin;
				if (threshold < gamepad->analog_button_thresholds[j])
					gamepad->analog_button_thresholds[j] = threshold;
			}
		}

		for (j = 0; j < k_gamepad_button_count; j++)
		{
			bool down = (word)(g_input_digital_button_mask_table[j] & state.Gamepad.wButtons) > 0;

			gamepad->button_frames_down[j] = down ? MIN(gamepad->button_frames_down[j] + 1, 0xff) : 0;
			gamepad->button_msec_down[j] = down ? MIN(gamepad->button_msec_down[j] + milliseconds, 0xffff) : 0;
		}

		gamepad->thumbsticks[0] = input_thumbstick_dead_zone(state.Gamepad.sThumbLX);
		gamepad->thumbsticks[1] = input_thumbstick_dead_zone(state.Gamepad.sThumbLY);
		gamepad->thumbsticks[2] = input_thumbstick_dead_zone(state.Gamepad.sThumbRX);
		gamepad->thumbsticks[3] = input_thumbstick_dead_zone(state.Gamepad.sThumbRY);
	}
}

// Sends each gamepad its motor speeds, or 0 while the game is paused or input is suppressed.
// @retail 0x124ee0
void input_send_rumble(void)
{
	bool stopped = g_input_globals.feedback_suppressed || g_input_globals.suppressed;

	if (!g_current_game_options || !g_current_game_options->is_running || g_game_time_globals->active && g_game_time_globals->is_paused)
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

// Notes gamepads put in or taken out, reads the others and sends them their rumble.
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

// Gets the state of a gamepad: null without one, the blank state while input is suppressed.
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

/* 1 for a standard gamepad, 2 for the alternate one, 0 for none */
// @retail 0x1249d0
long input_get_gamepad_type(short gamepad_index)
{
	if (g_input_globals.gamepads[gamepad_index])
		return g_input_globals.gamepad_types[gamepad_index];
	return 0;
}

// Gets the drive letter of a memory unit, or of the built-in save drive for 0; false if absent.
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

// Sets the speeds of the two rumble motors of a gamepad, or 0 when its player turned vibration off.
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
